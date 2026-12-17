#include "merge_score.h"

#include <algorithm>
#include <array>
#include <bit>
#include <cassert>
#include <cmath>
#include <cstddef>
#include <limits>

namespace coacd::merge_score {
namespace {

using Point = std::array<double, 3>;
constexpr double infinity = std::numeric_limits<double>::infinity();
constexpr size_t leaf_capacity = 4;

struct Bounds {
    Point lo, hi;
};
struct TriangleRow {
    Bounds bounds;
    size_t id;
    Point midpoint;
};
struct Node {
    Bounds bounds;
    size_t begin, end;
};
struct QueryFrame {
    size_t node;
    double lower2;
};

// Layout starts at an aligned cursor; every row preserves alignment.
static_assert(alignof(TriangleRow) == alignof(Node) && alignof(Node) == alignof(QueryFrame));
static_assert(alignof(Node) <= alignof(std::max_align_t));

} // namespace

deps_status measure(size_t triangles, Layout &out)
{
    if (!triangles) return DEPS_NO_RESULT;
    // Split at the median to a fixed depth. Each leaf has 1..4 triangles.
    const size_t leaves = std::bit_ceil(1 + (triangles - 1) / leaf_capacity);
    const size_t nodes = 2 * leaves - 1;
    const size_t frames = std::bit_width(leaves);
    size_t bytes = 0;
    const auto add = [&](size_t count, size_t width) {
        if (count > (size_t(PTRDIFF_MAX) - bytes) / width) return false;
        bytes += count * width;
        return true;
    };
    if (!add(triangles, sizeof(TriangleRow)) || !add(nodes, sizeof(Node)) || !add(frames, sizeof(QueryFrame)))
        return DEPS_OUT_OF_MEMORY;
    out = {nodes, frames, bytes};
    return DEPS_OK;
}

namespace {

template<class Scalar>
const Scalar *row(deps_rows rows, size_t i)
{
    assert(i < rows.count);
    return reinterpret_cast<const Scalar *>(static_cast<const unsigned char *>(rows.data) + i * rows.stride);
}

Point point(deps_rows rows, size_t i)
{
    const auto *p = row<double>(rows, i);
    return {p[0], p[1], p[2]};
}

std::array<Point, 3> triangle(deps_mesh_view mesh, size_t id)
{
    const auto *face = row<int>(mesh.triangles, id);
    return {point(mesh.points, size_t(face[0])), point(mesh.points, size_t(face[1])),
            point(mesh.points, size_t(face[2]))};
}

Point sub(const Point &a, const Point &b)
{
    return {a[0] - b[0], a[1] - b[1], a[2] - b[2]};
}

double dot(const Point &a, const Point &b)
{
    return a[0] * b[0] + a[1] * b[1] + a[2] * b[2];
}

// Difference of products with the rounding error of the second product
// restored. Avoid a Gram determinant or an area cutoff for thin faces.
double difference_of_products(double a, double b, double c, double d)
{
    const double cd = c * d;
    return std::fma(a, b, -cd) + std::fma(-c, d, cd);
}

Point cross(const Point &a, const Point &b)
{
    return {difference_of_products(a[1], b[2], a[2], b[1]),
            difference_of_products(a[2], b[0], a[0], b[2]),
            difference_of_products(a[0], b[1], a[1], b[0])};
}

double segment_distance2(const Point &from_start, const Point &edge)
{
    const double length2 = dot(edge, edge);
    if (length2 == 0) return dot(from_start, from_start);
    const double t = std::clamp(dot(from_start, edge) / length2, 0.0, 1.0);
    const Point delta{from_start[0] - t * edge[0], from_start[1] - t * edge[1],
                      from_start[2] - t * edge[2]};
    return dot(delta, delta);
}

double triangle_distance2(const Point &p, const std::array<Point, 3> &t)
{
    const Point ab = sub(t[1], t[0]), bc = sub(t[2], t[1]), ca = sub(t[0], t[2]);
    const Point ap = sub(p, t[0]), bp = sub(p, t[1]), cp = sub(p, t[2]);
    const Point normal = cross(ab, sub(t[2], t[0]));
    const double normal2 = dot(normal, normal);
    // Orthogonal projection does not change the edge-side dot products.
    if (normal2 > 0 && dot(cross(ab, ap), normal) >= 0 && dot(cross(bc, bp), normal) >= 0 &&
        dot(cross(ca, cp), normal) >= 0) {
        const double height = dot(normal, ap);
        return (height / normal2) * height;
    }
    // Includes collinear and repeated vertices, without normalizing a zero normal.
    return std::min({segment_distance2(ap, ab), segment_distance2(bp, bc), segment_distance2(cp, ca)});
}

void grow(Bounds &box, const Bounds &by)
{
    for (size_t axis = 0; axis < 3; ++axis) {
        box.lo[axis] = std::min(box.lo[axis], by.lo[axis]);
        box.hi[axis] = std::max(box.hi[axis], by.hi[axis]);
    }
}

void build_tree(deps_mesh_view mesh, TriangleRow *rows, Node *nodes, size_t node_count)
{
    const size_t count = mesh.triangles.count;
    for (size_t i = 0; i < count; ++i) {
        const auto t = triangle(mesh, i);
        Bounds bounds{t[0], t[0]};
        grow(bounds, {t[1], t[1]});
        grow(bounds, {t[2], t[2]});
        Point midpoint;
        for (size_t axis = 0; axis < midpoint.size(); ++axis)
            midpoint[axis] = 0.5 * bounds.lo[axis] + 0.5 * bounds.hi[axis];
        rows[i] = {bounds, i, midpoint};
    }
    nodes[0] = {{}, 0, count};
    for (size_t i = 0; i < node_count; ++i) {
        Node &node = nodes[i];
        assert(node.begin < node.end && node.end <= count);
        node.bounds = rows[node.begin].bounds;
        for (size_t j = node.begin + 1; j < node.end; ++j) grow(node.bounds, rows[j].bounds);
        const size_t left = 2 * i + 1;
        if (left >= node_count) {
            assert(node.end - node.begin <= leaf_capacity);
            continue;
        }
        const Point width = sub(node.bounds.hi, node.bounds.lo);
        const size_t axis = size_t(std::max_element(width.begin(), width.end()) - width.begin());
        const size_t mid = node.begin + (node.end - node.begin) / 2;
        std::nth_element(rows + node.begin, rows + mid, rows + node.end,
                         [axis](const TriangleRow &a, const TriangleRow &b) {
            const double ca = a.midpoint[axis];
            const double cb = b.midpoint[axis];
            return ca < cb || (ca == cb && a.id < b.id);
        });
        nodes[left] = {{}, node.begin, mid};
        nodes[left + 1] = {{}, mid, node.end};
    }
}

double box_distance2(const Point &p, const Bounds &bounds)
{
    double sum = 0;
    for (size_t axis = 0; axis < 3; ++axis) {
        const double delta = std::max({bounds.lo[axis] - p[axis], p[axis] - bounds.hi[axis], 0.0});
        sum += delta * delta;
    }
    return sum;
}

// Return max(known_max2, nearest distance squared). A triangle hit at or below
// known_max2 proves this sample cannot increase the score. A box alone cannot.
double query_max2(deps_mesh_view target, const Point &p, const TriangleRow *rows, const Node *nodes,
                  const Layout &size, QueryFrame *stack, double known_max2, size_t &witness)
{
    double best2 = infinity;
    size_t pending = 1;
    stack[0] = {0, box_distance2(p, nodes[0].bounds)};
    while (pending) {
        const auto [id, lower2] = stack[--pending];
        // Leave a narrow roundoff margin at a nearly equal box bound.
        constexpr double slack = 1.0 + 16.0 * std::numeric_limits<double>::epsilon();
        if (lower2 > best2 * slack) continue;
        const size_t left = 2 * id + 1;
        if (left >= size.nodes) {
            const Node &node = nodes[id];
            for (size_t i = node.begin; i < node.end; ++i) {
                best2 = std::min(best2, triangle_distance2(p, triangle(target, rows[i].id)));
                if (best2 <= known_max2) {
                    witness = rows[i].id;
                    return known_max2;
                }
            }
        } else {
            QueryFrame near{left, box_distance2(p, nodes[left].bounds)};
            QueryFrame far{left + 1, box_distance2(p, nodes[left + 1].bounds)};
            if (far.lower2 < near.lower2) std::swap(near, far);
            // DFS holds at most one sibling per level plus the active node.
            assert(pending + 2 <= size.frames);
            stack[pending++] = far;
            stack[pending++] = near;
        }
    }
    return best2;
}

deps_status score_directed(deps_mesh_view target, deps_rows source, const Layout &size,
                           scratch_arena &arena, double &max2)
{
    const size_t mark = arena.used;
    auto *rows = static_cast<TriangleRow *>(scratch_take(&arena, target.triangles.count, sizeof(TriangleRow), alignof(TriangleRow)));
    auto *nodes = static_cast<Node *>(scratch_take(&arena, size.nodes, sizeof(Node), alignof(Node)));
    auto *stack = static_cast<QueryFrame *>(scratch_take(&arena, size.frames, sizeof(QueryFrame), alignof(QueryFrame)));
    if (!rows || !nodes || !stack) {
        scratch_rewind(&arena, mark);
        return DEPS_OUT_OF_MEMORY;
    }
    build_tree(target, rows, nodes, size.nodes);
    // Neighboring source samples may reuse the same proof. A miss does not
    // change the cutoff or traversal. The ID never leaves this target tree.
    const size_t no_witness = target.triangles.count;
    size_t witness = no_witness;
    for (size_t i = 0; i < source.count; ++i) {
        const Point p = point(source, i);
        if (witness != no_witness && triangle_distance2(p, triangle(target, witness)) <= max2)
            continue;
        max2 = query_max2(target, p, rows, nodes, size, stack, max2, witness);
    }
    scratch_rewind(&arena, mark);
    return DEPS_OK;
}

} // namespace

deps_status distance(deps_mesh_view a, deps_rows sa, const Layout &la,
                     deps_mesh_view b, deps_rows sb, const Layout &lb,
                     scratch_arena &arena, double *score)
{
    if (!sa.count || !sb.count) {
        *score = std::numeric_limits<double>::max();
        return DEPS_OK;
    }
    double max2 = 0;
    auto status = score_directed(b, sa, lb, arena, max2);
    if (status != DEPS_OK) return status;
    status = score_directed(a, sb, la, arena, max2);
    if (status != DEPS_OK) return status;
    *score = std::sqrt(max2);
    return DEPS_OK;
}

} // namespace coacd::merge_score
