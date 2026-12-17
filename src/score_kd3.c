// Preserve split swaps, leaf order and FP expressions.
#include "score_kd3.h"

#include <float.h>
#include <math.h>

static const uint32_t kd_leaf = UINT32_MAX;
enum { kd_leaf_size = 10 };
struct KdNodeAlignment { char pad; KdNode value; };
static const size_t kd_node_alignment = offsetof(struct KdNodeAlignment, value);

// Keep the ordered comparisons used by std::min/max/clamp, including NaNs.
static inline double min_double(double a, double b) { return b < a ? b : a; }
static inline double max_double(double a, double b) { return a < b ? b : a; }
static inline double clamp_double(double x, double lo, double hi) { return x < lo ? lo : hi < x ? hi : x; }

static inline const double *row(deps_rows points, size_t i)
{
    return (const double *)((const unsigned char *)points.data + i * points.stride);
}

static inline double squared_distance(const double *a, const double *b)
{
    double result = 0;
    for (int axis = 0; axis < 3; ++axis) {
        const double delta = a[axis] - b[axis];
        result += delta * delta;
    }
    return result;
}

double linear_gate(deps_rows a, deps_rows b)
{
    if (!a.count) return DBL_MAX;
    double best = DBL_MAX;
    for (size_t i = 0; i < a.count; ++i) {
        const double *query = row(a, i);
        for (size_t j = 0; j < b.count; ++j) {
            const double candidate = squared_distance(query, row(b, j));
            if (candidate < best) best = candidate;
        }
        if (best == 0) break;
    }
    return sqrt(best);
}

// Every branch has a distinct cut between adjacent rows in the final
// permutation. Reserve n-1 branch slots without counting or moving nodes.
// Place nodes first, then row IDs. Round up for packing two trees.
bool kd_bytes(size_t n, size_t *bytes)
{
    const size_t slots = n > kd_leaf_size ? n - 1 : 0;
    const size_t alignment = kd_node_alignment;
    const size_t limit = PTRDIFF_MAX - (alignment - 1);
    if (n >= kd_leaf || n > limit / sizeof(uint32_t)) return false;
    const size_t ids = n * sizeof(uint32_t);
    if (slots > (limit - ids) / sizeof(KdNode)) return false;
    *bytes = (slots * sizeof(KdNode) + ids + alignment - 1) & ~(alignment - 1);
    return true;
}

static inline const double *kd_point(const KdTree *tree, uint32_t i)
{
    return row(tree->points, tree->ids[i]);
}

static inline void kd_axis_bounds(const KdTree *tree, uint32_t first, uint32_t end, unsigned axis,
                                  double *low, double *high)
{
    *low = *high = kd_point(tree, first)[axis];
    for (uint32_t i = first + 1; i < end; ++i) {
        const double v = kd_point(tree, i)[axis];
        if (v < *low) *low = v;
        if (v > *high) *high = v;
    }
}

static inline KdBounds kd_bounds(const KdTree *tree, uint32_t first, uint32_t end)
{
    KdBounds box;
    const double *p = kd_point(tree, first);
    for (unsigned axis = 0; axis < 3; ++axis) box.low[axis] = box.high[axis] = p[axis];
    for (uint32_t i = first + 1; i < end; ++i) {
        p = kd_point(tree, i);
        for (unsigned axis = 0; axis < 3; ++axis) {
            if (p[axis] < box.low[axis]) box.low[axis] = p[axis];
            if (p[axis] > box.high[axis]) box.high[axis] = p[axis];
        }
    }
    return box;
}

static inline uint32_t kd_partition(KdTree *tree, uint32_t first, uint32_t end, unsigned axis, double cut)
{
    // Two passes: first move <cut left, then move ==cut next-> Check the
    // right offset before decrement to preserve the original unsigned loop.
    uint32_t left = 0;
    const uint32_t n = end - first;
    uint32_t limit[2];
    for (int pass = 0; pass < 2; ++pass) {
        uint32_t right = n - 1;
        for (;;) {
            while (left <= right) {
                const double v = kd_point(tree, first + left)[axis];
                if (!(pass == 0 ? v < cut : v <= cut)) break;
                ++left;
            }
            while (right && left <= right) {
                const double v = kd_point(tree, first + right)[axis];
                if (!(pass == 0 ? v >= cut : v > cut)) break;
                --right;
            }
            if (left > right || !right) break;
            const uint32_t id = tree->ids[first + left];
            tree->ids[first + left] = tree->ids[first + right];
            tree->ids[first + right] = id;
            ++left;
            --right;
        }
        limit[pass] = left;
    }
    return first + (n / 2 < limit[0] ? limit[0] : limit[1] < n / 2 ? limit[1] : n / 2);
}

static inline unsigned kd_axis(const KdTree *tree, const KdBuildFrame *frame)
{
    double span[3];
    for (unsigned i = 0; i < 3; ++i) span[i] = frame->box.high[i] - frame->box.low[i];
    const double max_span = max_double(span[0], max_double(span[1], span[2]));
    double spread = -1;
    unsigned axis = 0;
    for (unsigned i = 0; i < 3; ++i) {
        if (span[i] > (1 - 0.00001) * max_span) {
            double low, high;
            kd_axis_bounds(tree, frame->first, frame->end, i, &low, &high);
            if (high - low > spread) {
                spread = high - low;
                axis = i;
            }
        }
    }
    return axis;
}

static deps_status kd_divide(KdTree *tree, KdFrame *frames, size_t capacity)
{
    if (!capacity) return DEPS_OUT_OF_MEMORY;
    frames[0].build = (KdBuildFrame){tree->bounds, {{0},{0}}, 0, 0, (uint32_t)tree->points.count, 0, 0};
    size_t depth = 1;
    uint32_t root = kd_leaf;
    KdBounds child = {0};
    while (depth) {
        KdBuildFrame *frame = &frames[depth - 1].build;
        if (frame->phase == 0) {
            if (frame->end - frame->first <= kd_leaf_size) {
                child = kd_bounds(tree, frame->first, frame->end);
                root = kd_leaf;
                --depth;
                continue;
            }
            if (depth == capacity) return DEPS_OUT_OF_MEMORY;
            const unsigned axis = kd_axis(tree, frame);
            double low, high;
            kd_axis_bounds(tree, frame->first, frame->end, axis, &low, &high);
            frame->cut = clamp_double((frame->box.low[axis] + frame->box.high[axis]) / 2, low, high);
            frame->split = kd_partition(tree, frame->first, frame->end, axis, frame->cut);
            if (frame->split == frame->first || frame->split == frame->end) return DEPS_ERROR;
            KdNode *node = &tree->nodes[frame->split - 1];
            node->axis = axis;
            node->split = frame->split;
            KdBounds box = frame->box;
            box.high[axis] = frame->cut;
            frame->phase = 1;
            frames[depth++].build = (KdBuildFrame){box, {{0},{0}}, 0, frame->first, frame->split, 0, 0};
        } else {
            KdNode *node = &tree->nodes[frame->split - 1];
            if (frame->phase == 1) {
                // Left child used this frame slot and has returned.
                node->left = root;
                frame->left_box = child;
                KdBounds box = frame->box;
                box.low[node->axis] = frame->cut;
                frame->phase = 2;
                frames[depth++].build = (KdBuildFrame){box, {{0},{0}}, 0, frame->split, frame->end, 0, 0};
            } else {
                node->right = root;
                node->low = frame->left_box.high[node->axis];
                node->high = child.low[node->axis];
                for (unsigned i = 0; i < 3; ++i) {
                    child.low[i] = min_double(frame->left_box.low[i], child.low[i]);
                    child.high[i] = max_double(frame->left_box.high[i], child.high[i]);
                }
                root = frame->split - 1;
                --depth;
            }
        }
    }
    tree->root = root;
    tree->bounds = child;
    return DEPS_OK;
}

// Borrows input and aligned scratch until last query. No allocation or
// publication on exhaustion. Scratch contents may change on build error.
deps_status kd_build(deps_rows points, void *block, size_t capacity, KdFrame *frames, size_t frame_capacity, KdTree *out)
{
    size_t required;
    if (!kd_bytes(points.count, &required) || capacity < required || (required && !block)) return DEPS_OUT_OF_MEMORY;
    if ((uintptr_t)block % kd_node_alignment) return DEPS_ERROR;
    KdTree tree = {.points = points, .root = kd_leaf};
    if (points.count) {
        const size_t slots = points.count > kd_leaf_size ? points.count - 1 : 0;
        if (slots) tree.nodes = block;
        tree.ids = (uint32_t *)((unsigned char *)block + slots * sizeof(KdNode));
        for (uint32_t i = 0; i < points.count; ++i) tree.ids[i] = i;
        tree.bounds = kd_bounds(&tree, 0, (uint32_t)points.count);
        const deps_status status = kd_divide(&tree, frames, frame_capacity);
        if (status != DEPS_OK) return status;
    }
    *out = tree;
    return DEPS_OK;
}

typedef struct KdQuery {
    double point[3];
    double axis_dist[3];
    size_t *ids, count, limit;
    double *squared;
} KdQuery;

static inline void kd_insert(KdQuery *query, double distance, size_t id)
{
    size_t i = query->count;
    if (i == query->limit) {
        // A full list drops the last row only for a strict improvement.
        --i;
        if (!(query->squared[i] > distance)) return;
    } else {
        ++query->count;
    }
    for (; i && query->squared[i - 1] > distance; --i) {
        query->squared[i] = query->squared[i - 1];
        query->ids[i] = query->ids[i - 1];
    }
    query->squared[i] = distance;
    query->ids[i] = id;
}

// The successful build already proved the same frame span is large enough.
static void kd_search(const KdTree *tree, KdQuery *query, double bound, KdFrame *frames)
{
    uint32_t root = tree->root, first = 0, end = (uint32_t)tree->points.count;
    size_t depth = 0;
    for (;;) {
        while (root != kd_leaf) {
            const KdNode *node = &tree->nodes[root];
            const unsigned axis = node->axis;
            const double d1 = query->point[axis] - node->low;
            const double d2 = query->point[axis] - node->high;
            const bool left_first = (d1 + d2) < 0;
            const double delta = left_first ? d2 : d1;
            const double cut = delta * delta;
            const double prior = query->axis_dist[axis];
            // Save the far child's axis state so each pending sibling can be popped once.
            KdSearchFrame *next = &frames[depth++].search;
            *next = (KdSearchFrame){bound + cut - prior,
                {query->axis_dist[0], query->axis_dist[1], query->axis_dist[2]},
                left_first ? node->right : node->left, left_first ? node->split : first,
                left_first ? end : node->split};
            next->axis_dist[axis] = cut;
            root = left_first ? node->left : node->right;
            if (left_first) end = node->split;
            else first = node->split;
        }
        const double worst = query->squared[query->limit - 1];
        for (uint32_t i = first; i < end; ++i) {
            const double distance = squared_distance(query->point, kd_point(tree, i));
            if (distance < worst) kd_insert(query, distance, tree->ids[i]);
        }
        for (;;) {
            if (!depth) return;
            const KdSearchFrame *next = &frames[--depth].search;
            if (next->bound <= query->squared[query->limit - 1]) {
                query->axis_dist[0] = next->axis_dist[0];
                query->axis_dist[1] = next->axis_dist[1];
                query->axis_dist[2] = next->axis_dist[2];
                bound = next->bound;
                root = next->root;
                first = next->first;
                end = next->end;
                break;
            }
        }
    }
}

size_t kd_nearest(const KdTree *tree, const double *p, size_t k, size_t *ids, double *squared, KdFrame *frames)
{
    if (!k) return 0;
    squared[k - 1] = DBL_MAX;
    if (!tree->points.count) return 0;
    KdQuery query = {{p[0], p[1], p[2]}, {0}, ids, 0, k, squared};
    double bound = 0;
    for (unsigned i = 0; i < 3; ++i) {
        const double coord = query.point[i];
        double delta;
        if (coord < tree->bounds.low[i]) delta = coord - tree->bounds.low[i];
        else if (coord > tree->bounds.high[i]) delta = coord - tree->bounds.high[i];
        else continue;
        query.axis_dist[i] = delta * delta;
        bound += query.axis_dist[i];
    }
    kd_search(tree, &query, bound, frames);
    return query.count;
}

static void cross(double out[3], const double a[3], const double b[3])
{
    out[0] = a[1] * b[2] - a[2] * b[1];
    out[1] = a[2] * b[0] - a[0] * b[2];
    out[2] = a[0] * b[1] - a[1] * b[0];
}

static bool same_direction(const double a[3], const double b[3])
{
    return a[0] * b[0] + a[1] * b[1] + a[2] * b[2] > 0;
}

static double dist_point2point(const double pt[3], const double p[3])
{
    return sqrt(pow(pt[0] - p[0], 2) + pow(pt[1] - p[1], 2) + pow(pt[2] - p[2], 2));
}

static double dist_point2segment(const double pt[3], const double s0[3], const double s1[3])
{
    // first we build a 3d triangle the compute the height, pt as the top point
    double BA[3], BC[3];
    BA[0] = pt[0] - s1[0];
    BA[1] = pt[1] - s1[1];
    BA[2] = pt[2] - s1[2];
    BC[0] = s0[0] - s1[0];
    BC[1] = s0[1] - s1[1];
    BC[2] = s0[2] - s1[2];

    // we calculate the projected vector along the segment
    double proj_dist = (BA[0] * BC[0] + BA[1] * BC[1] + BA[2] * BC[2]) / (sqrt(pow(BC[0], 2) + pow(BC[1], 2) + pow(BC[2], 2)));

    // we should make sure the projected point is within the segment, otherwise not consider it
    // if projected distance is negative or bigger than BC, it is out
    double valAB = sqrt(pow(BA[0], 2) + pow(BA[1], 2) + pow(BA[2], 2));
    double valBC = sqrt(pow(BC[0], 2) + pow(BC[1], 2) + pow(BC[2], 2));
    if (proj_dist < 0 || proj_dist > valBC)
        return DBL_MAX;
    return sqrt(pow(valAB, 2) - pow(proj_dist, 2));
}

static double dist_point2triangle(const double pt[3], const double tri_pt0[3], const double tri_pt1[3], const double tri_pt2[3])
{
    // calculate the funciton of the plane, n = (a, b, c)
    double _a = (tri_pt1[1] - tri_pt0[1]) * (tri_pt2[2] - tri_pt0[2]) - (tri_pt1[2] - tri_pt0[2]) * (tri_pt2[1] - tri_pt0[1]);
    double _b = (tri_pt1[2] - tri_pt0[2]) * (tri_pt2[0] - tri_pt0[0]) - (tri_pt1[0] - tri_pt0[0]) * (tri_pt2[2] - tri_pt0[2]);
    double _c = (tri_pt1[0] - tri_pt0[0]) * (tri_pt2[1] - tri_pt0[1]) - (tri_pt1[1] - tri_pt0[1]) * (tri_pt2[0] - tri_pt0[0]);
    double a = _a / sqrt(pow(_a, 2) + pow(_b, 2) + pow(_c, 2));
    double b = _b / sqrt(pow(_a, 2) + pow(_b, 2) + pow(_c, 2));
    double c = _c / sqrt(pow(_a, 2) + pow(_b, 2) + pow(_c, 2));
    double d = 0 - (a * tri_pt0[0] + b * tri_pt0[1] + c * tri_pt0[2]);

    // distance can be calculated directly using the function, then we get the projected point as well
    double dist = fabs(a * pt[0] + b * pt[1] + c * pt[2] + d) / sqrt(pow(a, 2) + pow(b, 2) + pow(c, 2));
    double proj_pt[3];
    const double plane_value = pt[0] * a + pt[1] * b + pt[2] * c + d;
    const short side = plane_value > 1e-8 ? 1 : plane_value < -1 * 1e-8 ? -1 : 0;
    if (side == 1)
    {
        proj_pt[0] = pt[0] - a * dist;
        proj_pt[1] = pt[1] - b * dist;
        proj_pt[2] = pt[2] - c * dist;
    }
    else if (side == -1)
    {
        proj_pt[0] = pt[0] + a * dist;
        proj_pt[1] = pt[1] + b * dist;
        proj_pt[2] = pt[2] + c * dist;
    }
    else
    {
        for (unsigned axis = 0; axis < 3; ++axis) proj_pt[axis] = pt[axis];
    }

    // judge if the projected point is within the triangle
    // we calculate the cross product of each edge and the line with the point, to see if the results are all along the normal direction
    const double normal[3] = {a, b, c};
    double AB[3], BC[3], CA[3], AP[3], BP[3], CP[3];
    AB[0] = tri_pt1[0] - tri_pt0[0];
    AB[1] = tri_pt1[1] - tri_pt0[1];
    AB[2] = tri_pt1[2] - tri_pt0[2];
    BC[0] = tri_pt2[0] - tri_pt1[0];
    BC[1] = tri_pt2[1] - tri_pt1[1];
    BC[2] = tri_pt2[2] - tri_pt1[2];
    CA[0] = tri_pt0[0] - tri_pt2[0];
    CA[1] = tri_pt0[1] - tri_pt2[1];
    CA[2] = tri_pt0[2] - tri_pt2[2];
    AP[0] = proj_pt[0] - tri_pt0[0];
    AP[1] = proj_pt[1] - tri_pt0[1];
    AP[2] = proj_pt[2] - tri_pt0[2];
    BP[0] = proj_pt[0] - tri_pt1[0];
    BP[1] = proj_pt[1] - tri_pt1[1];
    BP[2] = proj_pt[2] - tri_pt1[2];
    CP[0] = proj_pt[0] - tri_pt2[0];
    CP[1] = proj_pt[1] - tri_pt2[1];
    CP[2] = proj_pt[2] - tri_pt2[2];

    double AB_AP[3];
    cross(AB_AP, AB, AP);
    double BC_BP[3];
    cross(BC_BP, BC, BP);
    double CA_CP[3];
    cross(CA_CP, CA, CP);

    // if all the cross product are parallel with normal, then the projected point is within the triangle
    // else, we should calculate the shortest distance to three edges
    if (same_direction(AB_AP, normal) && same_direction(BC_BP, normal) && same_direction(CA_CP, normal))
    {
        return dist;
    }
    else // if not within the triangle, we calculate the distance to 3 edges and 3 points and use the min
    {
        double dist_pt2AB = dist_point2segment(pt, tri_pt0, tri_pt1);
        double dist_pt2BC = dist_point2segment(pt, tri_pt1, tri_pt2);
        double dist_pt2CA = dist_point2segment(pt, tri_pt2, tri_pt0);
        double dist_pt2A = dist_point2point(pt, tri_pt0);
        double dist_pt2B = dist_point2point(pt, tri_pt1);
        double dist_pt2C = dist_point2point(pt, tri_pt2);

        return min_double(min_double(min_double(dist_pt2AB, dist_pt2BC), dist_pt2CA),
                   min_double(min_double(dist_pt2A, dist_pt2B), dist_pt2C));
    }
}

static double score_face_pass(deps_rows queries, const KdTree *tree, KdFrame *frames, deps_mesh_view mesh,
                       const int *faces, double cmax)
{
    const double sample_fallback = 10;
    enum { neighbor_count = 10 };
    for (size_t i = 0; i < queries.count; ++i)
    {
        size_t ret_index[neighbor_count] = {0};
        double out_dist_sqr[neighbor_count] = {0};
        const double *query = row(queries, i);
        const size_t num_results = kd_nearest(tree, query, neighbor_count, ret_index, out_dist_sqr, frames);
        const double prune_at = min_double(cmax, sample_fallback);
        double cmin = DBL_MAX;
        for (size_t j = 0; j < num_results; ++j)
        {
            const int *face = (const int *)((const unsigned char *)mesh.triangles.data +
                                 (size_t)faces[ret_index[j]] * mesh.triangles.stride);
            const double distance = dist_point2triangle(query, row(mesh.points, (size_t)face[0]),
                                                               row(mesh.points, (size_t)face[1]),
                                                               row(mesh.points, (size_t)face[2]));
            if (distance < cmin)
            {
                cmin = distance;
                if (cmin < 1e-14 || cmin <= prune_at) break;
            }
        }
        if (cmin > sample_fallback) cmin = sqrt(out_dist_sqr[0]);
        if (cmin > cmax && DBL_MAX > cmin) cmax = cmin;
    }
    return cmax;
}

double score_face_pair(deps_mesh_view a, deps_sample_view sa, const KdTree *first,
                       deps_mesh_view b, deps_sample_view sb, const KdTree *second, KdFrame *frames)
{
    const double cmax = score_face_pass(sb.points, first, frames, a, sa.faces, 0);
    return score_face_pass(sa.points, second, frames, b, sb.faces, cmax);
}
