/* CoACD arena adaptation of Antti Kuukka's public-domain 3D QuickHull.
   Original approach: seed a tetrahedron from extreme points, assign each
   outside point to the first accepting face, and process those faces FIFO.
   Extrude to each face's farthest point across the ordered horizon, then
   reassign the removed faces' outside points in order. Emit by half-edge DFS.
   Changed from the original storage approach: replace owning vectors,
   per-face conflict vectors, and the deque with caller-owned arena slices,
   ordered point links, and an index-based queue. The hull algorithm stays
   the same, including float predicates, ties, LIFO slot reuse, planar apex,
   and vertex discovery order. */
#include "quickhull_arena.h"

#include <float.h>
#include <limits.h>
#include <math.h>
#include <stdint.h>
#include <string.h>

#define NONE UINT32_MAX
typedef uint32_t Index;

typedef struct Vec { float x, y, z; } Vec;
typedef struct Plane { Vec normal; float offset, length_sq; } Plane;
typedef struct Edge { Index end, opposite, face, next; } Edge;
typedef struct FaceBuild {
    Plane plane;
    float far_dist;
    Index far_point, outside, last_outside, queue_next;
    uint8_t visible, horizon, queued;
} FaceBuild;
typedef struct FaceWalk {
    int triangle[3];
    Index parent, adjacent[3];
    uint8_t remaining;
} FaceWalk;
typedef struct Face {
    Index edge, stamp;
    union {
        FaceBuild build;
        FaceWalk output;
    } state;
} Face;

#define ALIGN_TAG(Type) struct Type##_alignment { char pad; Type value; }
#define ALIGN_OF(Type) offsetof(struct Type##_alignment, value)
ALIGN_TAG(Index);
ALIGN_TAG(Vec);
ALIGN_TAG(Face);
ALIGN_TAG(Edge);
ALIGN_TAG(int);
ALIGN_TAG(double);

typedef struct Hull {
    Vec *points;
    Index *links; /* Outside-point chains during build, dense indices during output. */
    Face *faces;
    Edge *edges;
    Index *work_faces, *work_edges;
    Index point_count, face_count, edge_count, capacity;
    Index free_face, free_edge, queue_first, queue_last;
    float epsilon, epsilon_sq;
} Hull;

typedef struct Prepared {
    const Vec *points;
    const Face *faces;
    const Index *point_order, *face_order;
    deps_hull_counts count;
} Prepared;
ALIGN_TAG(Prepared);

typedef struct Arena { unsigned char *data; size_t size, used; } Arena;

static void *take(Arena *arena, size_t count, size_t size, size_t align)
{
    const size_t pad = (align - arena->used % align) % align;
    const size_t left = arena->size - arena->used;
    if (pad > left || count > (left - pad) / size) return NULL;
    void *at = arena->data + arena->used + pad;
    arena->used += pad + count * size;
    return at;
}

#define TAKE(arena, count, Type) take((arena), (count), sizeof(Type), ALIGN_OF(Type))

/* Slices use one face-capacity budget. All topology row types have the same
   alignment on supported targets; point and link slices end on that boundary. */
typedef char layout_alignment[
    ALIGN_OF(Vec) == ALIGN_OF(Index) && ALIGN_OF(Index) == ALIGN_OF(Face) &&
    ALIGN_OF(Index) == ALIGN_OF(Edge) ? 1 : -1];
static const size_t topology_bytes = sizeof(Face) + 3 * sizeof(Edge) + 4 * sizeof(Index);

static Vec sub(Vec a, Vec b) { return (Vec){a.x - b.x, a.y - b.y, a.z - b.z}; }
static float dot(Vec a, Vec b) { return a.x*b.x + a.y*b.y + a.z*b.z; }
static int different(Vec a, Vec b) { return a.x != b.x || a.y != b.y || a.z != b.z; }
static Vec normal(Vec a, Vec b, Vec c)
{
    const Vec x = sub(a, c), y = sub(b, c);
    return (Vec){x.y*y.z - x.z*y.y, x.z*y.x - x.x*y.z, x.x*y.y - x.y*y.x};
}
static Plane plane(Vec n, Vec p) { return (Plane){n, -dot(n, p), dot(n, n)}; }
static float distance(Vec p, Plane f) { return dot(f.normal, p) + f.offset; }

static void face_edges(const Hull *h, Index f, Index edges[3])
{
    edges[0] = h->faces[f].edge;
    edges[1] = h->edges[edges[0]].next;
    edges[2] = h->edges[edges[1]].next;
}

static void tetrahedron(Hull *h, Index a, Index b, Index c, Index d)
{
    const Edge edges[] = {
        {b, 6, 0, 1}, {c, 9, 0, 2}, {a, 3, 0, 0},
        {c, 2, 1, 4}, {d, 11, 1, 5}, {a, 7, 1, 3},
        {a, 0, 2, 7}, {d, 5, 2, 8}, {b, 10, 2, 6},
        {b, 1, 3, 10}, {d, 8, 3, 11}, {c, 4, 3, 9},
    };
    memcpy(h->edges, edges, sizeof edges);
    for (Index i = 0; i < 4; ++i)
        h->faces[i] = (Face){.edge = 3*i, .state.build.outside = NONE};
    h->face_count = 4;
    h->edge_count = 12;
    h->free_face = h->free_edge = h->queue_first = h->queue_last = NONE;
}

static int add_outside(Hull *h, FaceBuild *face, Index index)
{
    const float d = distance(h->points[index], face->plane);
    if (!(d > 0 && d*d > h->epsilon_sq*face->plane.length_sq)) return 0;
    if (face->outside == NONE) face->outside = index;
    else h->links[face->last_outside] = index;
    h->links[index] = NONE;
    face->last_outside = index;
    if (d > face->far_dist) {
        face->far_dist = d;
        face->far_point = index;
    }
    return 1;
}

static Index other_point(const Hull *h, Index a, Index b, Index c)
{
    for (Index i = 0; i < h->point_count; ++i) {
        const Vec p = h->points[i];
        if (different(p, h->points[a]) && different(p, h->points[b]) && different(p, h->points[c])) return i;
    }
    return a;
}

static void swap_index(Index *a, Index *b)
{
    const Index t = *a;
    *a = *b;
    *b = t;
}

static deps_status pack_points(Hull *h, deps_rows input, Index extreme[6])
{
    const unsigned char *rows = input.data;
    Vec low = {0}, high = {0};
    for (Index i = 0; i < h->point_count; ++i) {
        const double *xyz = (const double *)(rows + (size_t)i*input.stride);
        for (unsigned axis = 0; axis < 3; ++axis)
            if (!(xyz[axis] >= -FLT_MAX && xyz[axis] <= FLT_MAX)) return DEPS_ERROR;
        const Vec p = {(float)xyz[0], (float)xyz[1], (float)xyz[2]};
        h->points[i] = p;
        if (!i) {
            low = high = p;
            continue;
        }
        if (p.x > high.x) { high.x = p.x; extreme[0] = i; }
        else if (p.x < low.x) { low.x = p.x; extreme[1] = i; }
        if (p.y > high.y) { high.y = p.y; extreme[2] = i; }
        else if (p.y < low.y) { low.y = p.y; extreme[3] = i; }
        if (p.z > high.z) { high.z = p.z; extreme[4] = i; }
        else if (p.z < low.z) { low.z = p.z; extreme[5] = i; }
    }
    const float bounds[] = {high.x, low.x, high.y, low.y, high.z, low.z};
    float scale = 0;
    for (unsigned i = 0; i < 6; ++i) if (fabsf(bounds[i]) > scale) scale = fabsf(bounds[i]);
    h->epsilon = 0.0001f * scale;
    h->epsilon_sq = h->epsilon*h->epsilon;
    return DEPS_OK;
}

static int initial_mesh(Hull *h, const Index extreme[6])
{
    Vec *p = h->points;
    const Index count = h->point_count;
    Index a = 0, b = count > 1 ? 1 : count-1, c = count > 2 ? 2 : count-1, d = count > 3 ? 3 : count-1;
    if (count <= 4) {
        if (distance(p[d], plane(normal(p[a], p[b], p[c]), p[a])) >= 0) swap_index(&a, &b);
        tetrahedron(h, a, b, c, d);
        return 1;
    }

    float far = h->epsilon_sq;
    for (unsigned i = 0; i < 6; ++i) {
        for (unsigned j = i + 1; j < 6; ++j) {
            const Vec diff = sub(p[extreme[i]], p[extreme[j]]);
            const float sq = dot(diff, diff);
            if (sq > far) {
                far = sq;
                a = extreme[i];
                b = extreme[j];
            }
        }
    }
    if (far == h->epsilon_sq) {
        tetrahedron(h, 0, 1, 2, 3);
        return 1;
    }
    const Vec ray = sub(p[b], p[a]);
    const float inv_length_sq = 1 / dot(ray, ray);
    far = h->epsilon_sq;
    for (Index i = 0; i < count; ++i) {
        const Vec diff = sub(p[i], p[a]);
        const float t = dot(diff, ray);
        const float sq = dot(diff, diff) - t*t*inv_length_sq;
        if (sq > far) { far = sq; c = i; }
    }
    if (far == h->epsilon_sq) {
        c = other_point(h, a, b, a);
        d = other_point(h, a, b, c);
        tetrahedron(h, a, b, c, d);
        return 1;
    }
    if (c == a || c == b) return 0; /* Vendor declines this simplex. */

    const Plane base = plane(normal(p[a], p[b], p[c]), p[a]);
    far = h->epsilon;
    d = 0;
    for (Index i = 0; i < count; ++i) {
        const float abs_dist = fabsf(distance(p[i], base));
        if (abs_dist > far) { far = abs_dist; d = i; }
    }
    if (far == h->epsilon) {
        const Vec n = normal(p[b], p[c], p[a]);
        d = count;
        p[d] = (Vec){n.x + p[0].x, n.y + p[0].y, n.z + p[0].z};
    }
    if (distance(p[d], base) >= 0) swap_index(&a, &b);
    tetrahedron(h, a, b, c, d);
    for (Index i = 0; i < 4; ++i) {
        Index edges[3];
        face_edges(h, i, edges);
        const Vec x = p[h->edges[edges[0]].end], y = p[h->edges[edges[1]].end], z = p[h->edges[edges[2]].end];
        h->faces[i].state.build.plane = plane(normal(x, y, z), x);
    }
    for (Index i = 0; i < count; ++i)
        for (Index j = 0; j < 4; ++j)
            if (add_outside(h, &h->faces[j].state.build, i)) break;
    return 1;
}

static void enqueue(Hull *h, Index f)
{
    FaceBuild *face = &h->faces[f].state.build;
    if (face->outside == NONE || face->queued) return;
    face->queued = 1;
    face->queue_next = NONE;
    if (h->queue_first == NONE) h->queue_first = f;
    else h->faces[h->queue_last].state.build.queue_next = f;
    h->queue_last = f;
}

static Index new_face(Hull *h)
{
    if (h->free_face != NONE) {
        const Index f = h->free_face;
        h->free_face = h->faces[f].state.build.far_point;
        h->faces[f].state.build.far_dist = 0;
        /* A recycled slot can still be in the FIFO. Keep its position. */
        return f;
    }
    if (h->face_count == h->capacity) return NONE;
    const Index f = h->face_count++;
    h->faces[f] = (Face){.state.build.outside = NONE};
    return f;
}

static Index new_edge(Hull *h)
{
    if (h->free_edge != NONE) {
        const Index e = h->free_edge;
        h->free_edge = h->edges[e].end;
        return e;
    }
    if (h->edge_count == 3*h->capacity) return NONE;
    return h->edge_count++;
}

static void discard_edge(Hull *h, Index edge)
{
    h->edges[edge].end = h->free_edge;
    h->free_edge = edge;
}

/* Keep the oracle's horizon seed and first-matching-edge swap order. */
static int order_horizon(const Edge *edges, Index *horizon, Index count)
{
    if (!count) return 0;
    for (Index i = 1; i < count; ++i) {
        const Index end = edges[horizon[i-1]].end;
        Index j = i;
        while (j < count && edges[edges[horizon[j]].opposite].end != end) ++j;
        if (j == count) return 0;
        swap_index(&horizon[i], &horizon[j]);
    }
    return 1;
}

static void discard_active(Hull *h, FaceBuild *face, Index active)
{
    Index *at = &face->outside, prev = NONE;
    while (*at != active && *at != NONE) {
        prev = *at;
        at = &h->links[*at];
    }
    if (*at == active) {
        *at = h->links[active];
        if (face->last_outside == active) face->last_outside = prev;
    }
}

static deps_status extrude(Hull *h, Index top, Index stamp)
{
    FaceBuild *first = &h->faces[top].state.build;
    const Index active = first->far_point;
    const Vec p = h->points[active];
    Index visible = 0, horizon = 0;
    /* Collect horizon edges from the front and pending visits from the back.
       Start with one visit. Each new visible face pops one and pushes at
       most three. Every horizon edge replaces a popped visit. Together they
       occupy at most 2*face_count + 1 entries of the 3*capacity slice. */
    Index *const limit = h->work_edges + 3*h->capacity;
    Index *pending = limit;
    *--pending = NONE;
    while (pending != limit) {
        const Index entered = *pending++;
        const Index id = entered == NONE ? top : h->edges[h->edges[entered].opposite].face;
        Face *face = &h->faces[id];
        FaceBuild *data = &face->state.build;
        if (face->edge == NONE) return DEPS_NO_RESULT;
        if (face->stamp == stamp) {
            if (data->visible) continue;
        } else {
            face->stamp = stamp;
            if (distance(p, data->plane) > 0) {
                data->visible = 1;
                data->horizon = 0;
                h->work_faces[visible++] = id;
                Index edges[3];
                face_edges(h, id, edges);
                for (unsigned j = 0; j < 3; ++j)
                    if (h->edges[edges[j]].opposite != entered) *--pending = edges[j];
                continue;
            }
        }
        if (entered == NONE) return DEPS_NO_RESULT;
        data->visible = 0;
        h->work_edges[horizon++] = entered;
        const Index from = h->edges[entered].face;
        Index edges[3];
        face_edges(h, from, edges);
        const unsigned side = edges[0] == entered ? 0 : (edges[1] == entered ? 1 : 2);
        h->faces[from].state.build.horizon |= (uint8_t)(1u << side);
    }
    if (!order_horizon(h->edges, h->work_edges, horizon)) {
        /* The oracle drops the selected point without requeuing this face. */
        discard_active(h, first, active);
        return DEPS_OK;
    }
    if (horizon > h->capacity) return DEPS_OUT_OF_MEMORY;

    /* The visit stack is dead. Keep two side edges per horizon edge. */
    Index *const side_edges = h->work_edges + horizon;
    Index reused = 0, outside = NONE, last = NONE;
    for (Index i = 0; i < visible; ++i) {
        const Index id = h->work_faces[i];
        FaceBuild *face = &h->faces[id].state.build;
        Index edges[3];
        face_edges(h, id, edges);
        for (unsigned j = 0; j < 3; ++j) {
            if (face->horizon & (1u << j)) continue;
            if (reused < 2*horizon) side_edges[reused++] = edges[j];
            else discard_edge(h, edges[j]);
        }
        /* Concatenate old conflict lists in visible-face order. Point links
           are rewritten only after reading the next old link. */
        if (face->outside != NONE) {
            if (outside == NONE) outside = face->outside;
            else h->links[last] = face->outside;
            last = face->last_outside;
        }
        face->outside = NONE;
        h->faces[id].edge = NONE;
        face->far_point = h->free_face;
        h->free_face = id;
    }
    while (reused < 2*horizon) {
        const Index e = new_edge(h);
        if (e == NONE) return DEPS_OUT_OF_MEMORY;
        side_edges[reused++] = e;
    }
    for (Index i = 0; i < horizon; ++i) {
        const Index ab = h->work_edges[i];
        const Index a = h->edges[h->edges[ab].opposite].end, b = h->edges[ab].end;
        const Index f = new_face(h);
        if (f == NONE) return DEPS_OUT_OF_MEMORY;
        h->work_faces[i] = f;
        const Index ca = side_edges[2*i], bc = side_edges[2*i+1];
        h->edges[ab].next = bc;
        h->edges[ab].face = f;
        h->edges[ca] = (Edge){a, side_edges[i ? 2*i-1 : 2*horizon-1], f, ab};
        h->edges[bc] = (Edge){active, side_edges[i+1 < horizon ? 2*(i+1) : 0], f, ca};
        h->faces[f].state.build.plane = plane(normal(h->points[a], h->points[b], p), p);
        h->faces[f].edge = ab;
    }
    for (Index i = outside; i != NONE;) {
        const Index next = h->links[i];
        if (i != active)
            for (Index j = 0; j < horizon; ++j)
                if (add_outside(h, &h->faces[h->work_faces[j]].state.build, i)) break;
        i = next;
    }
    for (Index i = 0; i < horizon; ++i) enqueue(h, h->work_faces[i]);
    return DEPS_OK;
}

static deps_status build(Hull *h, const Index extreme[6])
{
    if (!initial_mesh(h, extreme)) return DEPS_NO_RESULT;
    for (Index f = 0; f < 4; ++f) enqueue(h, f);
    Index stamp = 0;
    while (h->queue_first != NONE) {
        const Index id = h->queue_first;
        FaceBuild *face = &h->faces[id].state.build;
        h->queue_first = face->queue_next;
        face->queued = 0;
        if (face->outside == NONE || h->faces[id].edge == NONE) continue;
        /* Each extrusion consumes one conflict point, so stamp fits Index. */
        const deps_status status = extrude(h, id, ++stamp);
        if (status != DEPS_OK) return status;
    }
    return DEPS_OK;
}

static void order_face(Hull *h, Index id, Index parent, deps_hull_counts *count)
{
    Face *face = &h->faces[id];
    FaceWalk *walk = &face->state.output;
    face->stamp = NONE; /* Extrusion stamps never reach this value. */
    walk->parent = parent;
    walk->remaining = 3;
    h->work_faces[count->triangles++] = id;
    Index edges[3];
    face_edges(h, id, edges);
    for (unsigned j = 0; j < 3; ++j) {
        const Edge edge = h->edges[edges[j]];
        walk->adjacent[j] = h->edges[edge.opposite].face;
        /* Map the temporary planar apex to index zero, as in the oracle. */
        const Index vertex = edge.end == h->point_count ? 0 : edge.end;
        if (h->links[vertex] == NONE) {
            h->links[vertex] = (Index)count->points;
            h->work_edges[count->points++] = vertex;
        }
        /* Solver winding: [1, 2, 0]. */
        walk->triangle[(j+2)%3] = (int)h->links[vertex];
    }
}

static deps_hull_counts order_output(Hull *h)
{
    deps_hull_counts count = {0, 0};
    memset(h->links, 0xff, h->point_count * sizeof *h->links);
    Index id = 0;
    while (id < h->face_count && h->faces[id].edge == NONE) ++id;
    if (id == h->face_count) return count;
    order_face(h, id, NONE, &count);
    /* The oracle pushes 0, 1, 2 and visits on pop. Resume at the parent in
       reverse order to visit the same faces without duplicate stack entries.
       Reuse all edge work storage for first-discovery point order. */
    while (id != NONE) {
        FaceWalk *walk = &h->faces[id].state.output;
        if (!walk->remaining) {
            id = walk->parent;
            continue;
        }
        const Index adjacent = walk->adjacent[--walk->remaining];
        if (h->faces[adjacent].stamp == NONE || h->faces[adjacent].edge == NONE) continue;
        order_face(h, adjacent, id, &count);
        id = adjacent;
    }
    return count;
}

static void emit(const Prepared *prepared, deps_output *points, deps_output *triangles)
{
    for (size_t i = 0; i < prepared->count.points; ++i) {
        const Vec p = prepared->points[prepared->point_order[i]];
        const double row[] = {p.x, p.y, p.z};
        memcpy((unsigned char *)points->data + sizeof row * (points->size + i), row, sizeof row);
    }
    for (size_t i = 0; i < prepared->count.triangles; ++i) {
        const Face *f = &prepared->faces[prepared->face_order[i]];
        memcpy((unsigned char *)triangles->data + sizeof f->state.output.triangle * (triangles->size + i),
               f->state.output.triangle, sizeof f->state.output.triangle);
    }
    points->size += prepared->count.points;
    triangles->size += prepared->count.triangles;
}

static int valid_output(const deps_output *out, size_t size, size_t align)
{
    return out && out->size <= out->capacity && out->capacity <= PTRDIFF_MAX / (3*size) &&
        (!out->capacity || (out->data && (uintptr_t)out->data % align == 0));
}

size_t quickhull_arena_alignment(void) { return ALIGN_OF(Prepared); }

deps_status quickhull_arena_prepare(deps_rows input, void *scratch, size_t bytes,
                                    deps_hull_counts *counts, size_t *scratch_used)
{
    if (!counts || !input.count || !input.data || (uintptr_t)input.data % ALIGN_OF(double) || input.stride < 3*sizeof(double) ||
        input.stride % ALIGN_OF(double) || input.count > PTRDIFF_MAX / input.stride ||
        input.count > UINT32_MAX / 12 || input.count > INT_MAX) return DEPS_ERROR;
    if (!scratch || !bytes) return DEPS_OUT_OF_MEMORY;
    if (bytes > PTRDIFF_MAX || (uintptr_t)scratch % quickhull_arena_alignment()) return DEPS_ERROR;

    Arena arena = {scratch, bytes, 0};
    Prepared *prepared = TAKE(&arena, 1, Prepared);
    if (!prepared) return DEPS_OUT_OF_MEMORY;
    Hull h = {.point_count = (Index)input.count};
    h.points = TAKE(&arena, input.count + 1, Vec); /* Reserve the planar apex. */
    h.links = TAKE(&arena, input.count, Index);
    if (!h.points || !h.links) return DEPS_OUT_OF_MEMORY;
    const size_t point_bytes = arena.used;
    size_t capacity = (bytes - point_bytes) / topology_bytes;
    /* Do not assume the Euler bound for near-degenerate float topology. */
    if (capacity > UINT32_MAX / 6) capacity = UINT32_MAX / 6;
    if (capacity < 4) return DEPS_OUT_OF_MEMORY;
    h.capacity = (Index)capacity;
    h.faces = TAKE(&arena, capacity, Face);
    h.edges = TAKE(&arena, 3*capacity, Edge);
    h.work_faces = TAKE(&arena, capacity, Index);
    h.work_edges = TAKE(&arena, 3*capacity, Index);

    Index extreme[6] = {0};
    deps_status status = pack_points(&h, input, extreme);
    if (status != DEPS_OK) return status;
    status = build(&h, extreme);
    if (status != DEPS_OK) return status;
    const deps_hull_counts count = order_output(&h);
    *prepared = (Prepared){h.points, h.faces, h.work_edges, h.work_faces, count};
    *counts = count;
    if (scratch_used) *scratch_used = point_bytes + h.face_count*topology_bytes;
    return DEPS_OK;
}

static int valid_outputs(const deps_output *points, const deps_output *triangles)
{
    return points != triangles && valid_output(points, sizeof(double), ALIGN_OF(double)) &&
        valid_output(triangles, sizeof(int), ALIGN_OF(int));
}

deps_status quickhull_arena_emit(const void *scratch, deps_output *points, deps_output *triangles)
{
    if (!scratch || (uintptr_t)scratch % quickhull_arena_alignment() || !valid_outputs(points, triangles))
        return DEPS_ERROR;
    const Prepared *prepared = scratch;
    const deps_hull_counts count = prepared->count;
    if (count.points > points->capacity - points->size || count.triangles > triangles->capacity - triangles->size)
        return DEPS_OUT_OF_MEMORY;
    emit(prepared, points, triangles);
    return DEPS_OK;
}

deps_status quickhull_arena(deps_rows input, void *scratch, size_t bytes,
                            deps_output *points, deps_output *triangles, size_t *scratch_used)
{
    if (!valid_outputs(points, triangles)) return DEPS_ERROR;
    size_t used = 0;
    if (input.count) {
        deps_hull_counts count;
        deps_status status = quickhull_arena_prepare(input, scratch, bytes, &count, &used);
        if (status != DEPS_OK) return status;
        status = quickhull_arena_emit(scratch, points, triangles);
        if (status != DEPS_OK) return status;
    }
    if (scratch_used) *scratch_used = used;
    return DEPS_OK;
}
