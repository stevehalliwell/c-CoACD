#include "cost.h"
#include "merge_score.h"

#include <array>
#include <cmath>
#include <cstddef>
#include <cstdio>
#include <cstdlib>
#include <cstdint>
#include <utility>
#include <vector>

namespace {
using namespace coacd;
using Point = std::array<double, 3>;

struct PaddedPoint { Point p; double padding; };
struct PaddedFace { std::array<int, 3> indices; int padding; };
using Samples = std::vector<PaddedPoint>;

struct Mesh {
    Samples vertices;
    std::vector<PaddedFace> faces;
    void add(Point a, Point b, Point c)
    {
        const int i = int(vertices.size());
        vertices.insert(vertices.end(), {{a, -123}, {b, -123}, {c, -123}});
        faces.push_back({{i, i + 1, i + 2}, -123});
    }
    deps_mesh_view view() const
    {
        return {{vertices.data(), vertices.size(), sizeof(PaddedPoint)},
                {faces.data(), faces.size(), sizeof(PaddedFace)}};
    }
};

deps_rows view(const Samples &s) { return {s.data(), s.size(), sizeof(PaddedPoint)}; }

void check(bool condition, const char *message)
{
    if (condition) return;
    std::fprintf(stderr, "FAIL: %s\n", message);
    std::exit(1);
}

using Wide = std::array<long double, 3>;
Wide lift(Point p) { return {p[0], p[1], p[2]}; }
Wide difference(Wide a, Wide b) { return {a[0] - b[0], a[1] - b[1], a[2] - b[2]}; }
long double inner(Wide a, Wide b) { return a[0] * b[0] + a[1] * b[1] + a[2] * b[2]; }
long double orient(Wide a, Wide b, Wide c, size_t u, size_t v)
{
    return (b[u] - a[u]) * (c[v] - a[v]) - (b[v] - a[v]) * (c[u] - a[u]);
}

// Independent exhaustive oracle: explicitly project onto the plane in long
// double, then use 2D orientation on the dominant coordinate plane.
long double reference_distance(Point sample, std::array<Point, 3> corners)
{
    const Wide p = lift(sample);
    const Wide v[] = {lift(corners[0]), lift(corners[1]), lift(corners[2])};
    const Wide n{orient(v[0], v[1], v[2], 1, 2), orient(v[0], v[1], v[2], 2, 0),
                 orient(v[0], v[1], v[2], 0, 1)};
    size_t axis = 0;
    for (size_t i = 1; i < 3; ++i)
        if (std::abs(n[i]) > std::abs(n[axis])) axis = i;
    if (n[axis] != 0) {
        const auto height = inner(n, difference(p, v[0])) / std::sqrt(inner(n, n));
        const auto offset = height / std::sqrt(inner(n, n));
        const Wide q{p[0] - offset * n[0], p[1] - offset * n[1], p[2] - offset * n[2]};
        bool inside = true;
        for (size_t i = 0; i < 3; ++i) {
            const auto side = orient(v[i], v[(i + 1) % 3], q, (axis + 1) % 3, (axis + 2) % 3);
            inside &= (n[axis] > 0 ? side >= 0 : side <= 0);
        }
        if (inside) return std::abs(height);
    }
    long double best = std::numeric_limits<long double>::infinity();
    for (size_t i = 0; i < 3; ++i) {
        const Wide edge = difference(v[(i + 1) % 3], v[i]);
        const Wide delta = difference(p, v[i]);
        const auto length = std::sqrt(inner(edge, edge));
        Wide closest = delta;
        if (length > 0) {
            const Wide unit{edge[0] / length, edge[1] / length, edge[2] / length};
            const auto along = std::clamp(inner(delta, unit), 0.0L, length);
            for (size_t j = 0; j < 3; ++j) closest[j] -= along * unit[j];
        }
        best = std::min(best, std::sqrt(inner(closest, closest)));
    }
    return best;
}

double exhaustive(const Mesh &mesh, Point sample)
{
    long double best = std::numeric_limits<long double>::infinity();
    for (const auto &face : mesh.faces) {
        const auto &f = face.indices;
        const auto &v = mesh.vertices;
        best = std::min(best, reference_distance(sample, {v[f[0]].p, v[f[1]].p, v[f[2]].p}));
    }
    return double(best);
}

struct Comparisons {
    size_t count = 0;
    double largest_error_per_scale = 0;

    void near(double actual, double expected, double scale, const char *label)
    {
        const double error = std::abs(actual - expected);
        ++count;
        largest_error_per_scale = std::max(largest_error_per_scale, error / scale);
        if (error <= 2e-12 * scale + 2e-12 * std::abs(expected)) return;
        std::fprintf(stderr, "%s: actual=%.17g expected=%.17g error=%.17g scale=%.17g\n",
                     label, actual, expected, error, scale);
        check(false, "nearest-triangle oracle mismatch");
    }
};

merge_score::Layout layout(const Mesh &mesh)
{
    merge_score::Layout out;
    check(merge_score::measure(mesh.faces.size(), out) == DEPS_OK, "test tree size");
    return out;
}

double check_queries(const Mesh &mesh, const Samples &source, double scale, Comparisons &checks)
{
    // A degenerate origin triangle sets the first pass's max to the floor.
    // The second pass measures a single sample against the actual mesh.
    Mesh origin;
    origin.add({}, {}, {});
    const auto lm = layout(mesh), lo = layout(origin);
    MergeScoreScratch scratch;
    scratch_arena arena;
    check(scratch.reserve_index(std::max(lm.bytes, lo.bytes), arena) == DEPS_OK, "query reserve");
    double largest = 0;
    for (const auto &sample : source) {
        const double nearest = exhaustive(mesh, sample.p);
        for (double floor : {0.0, nearest * 0.75, nearest * 1.25, largest}) {
            const PaddedPoint p{{floor, 0, 0}, -123};
            double actual = -42;
            check(merge_score::distance(mesh.view(), {&p, 1, sizeof(p)}, lm,
                                        origin.view(), {&sample, 1, sizeof(sample)}, lo,
                                        arena, &actual) == DEPS_OK && arena.used == 0,
                  "bounded query score and rewind");
            checks.near(actual, std::max(floor, nearest), scale, "point/tree or bound");
        }
        largest = std::max(largest, nearest);
    }
    return largest;
}

void check_known(Comparisons &checks)
{
    const auto sample = [&](std::array<Point, 3> t, Point p, double answer) {
        Mesh mesh;
        mesh.add(t[0], t[1], t[2]);
        checks.near(check_queries(mesh, {{p, -123}}, 1, checks), answer, 1, "analytic/oracle");
        Mesh reverse;
        reverse.add(t[2], t[1], t[0]);
        checks.near(check_queries(reverse, {{p, -123}}, 1, checks), answer, 1, "analytic/reversed");
    };
    const Point a{0, 0, 0}, b{4, 0, 0}, c{0, 4, 0};
    sample({a, b, c}, {1, 1, 3}, 3);                 // Interior projection
    sample({a, b, c}, {2, -3, 4}, 5);                // Outside, nearest edge
    sample({a, b, c}, {-1, -2, -2}, 3);              // Outside, nearest vertex
    sample({a, b, c}, {2, 2, 0}, 0);                 // On diagonal edge
    sample({a, b, {2, 0, 0}}, {2, 3, 4}, 5);         // Three distinct collinear corners
    sample({a, a, b}, {2, 0, 1}, 1);                 // Zero-length edge
    sample({a, a, a}, {1, 2, 2}, 3);                 // Point triangle
    constexpr double w = 0x1p-28;
    sample({a, {1, 1, 0}, {0.5 - w, 0.5 + w, 0}}, {0.5 - w / 2, 0.5 + w / 2, 0}, 0);
    sample({a, {1, 1, 0}, {0.5 - w, 0.5 + w, 0}}, {0.5 + w, 0.5 - w, 0}, std::sqrt(2.0) * w);

    // All split-axis keys tie, and only the last triangle covers the interior.
    Mesh tied;
    for (int i = 0; i < 17; ++i) tied.add(a, b, i == 16 ? c : a);
    check_queries(tied, {{{1, 1, 0}, -123}, {{-1, 0, 0}, -123}}, 1, checks);
}

struct Random {
    uint32_t state = 0x5f13a429;
    double step() {
        state = state * 1664525u + 1013904223u;
        return (double(state >> 22) - 512.0) / 64.0;
    }
    Point point() { return {step(), step(), step()}; }
};

Mesh varied(Random &rng, size_t count, double scale, double shift)
{
    const auto transform = [=](Point p) {
        return Point{scale * (shift + p[0]), scale * (p[1] - 3), scale * p[2]};
    };
    Mesh mesh;
    for (size_t i = 0; i < count; ++i) {
        Point a = rng.point(), b = rng.point(), c = rng.point();
        if (i % 7 == 0) c = b = a;
        if (i % 7 == 1 || i % 7 == 2) {
            for (size_t j = 0; j < 3; ++j) c[j] = 0.25 * a[j] + 0.75 * b[j];
            if (i % 7 == 2) c[i % 3] += 0x1p-28;
        }
        if (i % 2) std::swap(a, c);
        mesh.add(transform(a), transform(b), transform(c));
    }
    return mesh;
}

Samples queries(Random &rng, const Mesh &target, double scale)
{
    Samples out;
    for (size_t i = 0; i < 24; ++i) {
        const auto p = rng.point();
        out.push_back({{scale * p[0], scale * p[1], scale * p[2]}, -123});
        out.push_back(target.vertices[(7 * i) % target.vertices.size()]);
    }
    return out;
}

void check_arena(const Mesh &large, const Mesh &small, const Samples &sa, const Samples &sb,
                 double expected, Comparisons &checks)
{
    using merge_score::distance;
    const auto la = layout(large), lb = layout(small);
    check(la.bytes > lb.bytes, "distinct test sizes");
    MergeScoreScratch scratch;
    scratch_arena arena;
    check(scratch.reserve_index(lb.bytes, arena) == DEPS_OK && arena.capacity == lb.bytes, "fresh small reserve");
    double score = -42;
    check(distance(small.view(), view(sa), lb, small.view(), view(sb), lb, arena, &score) == DEPS_OK &&
          !arena.used && arena.peak == lb.bytes, "small pair exact capacity");

    constexpr size_t mark = alignof(std::max_align_t);
    check(scratch.reserve_index(mark + la.bytes, arena) == DEPS_OK && arena.capacity == mark + la.bytes,
          "grow before borrowing");
    auto *prefix = static_cast<unsigned char *>(scratch_take(&arena, mark, 1, 1));
    check(prefix && arena.used == mark, "allocate before mark");
    std::fill_n(prefix, mark, 0xCD);
    for (bool large_first : {false, true}) {
        auto short_view = arena;
        --short_view.capacity;
        score = -42;
        const auto status = large_first
            ? distance(small.view(), view(sb), lb, large.view(), view(sa), la, short_view, &score)
            : distance(large.view(), view(sa), la, small.view(), view(sb), lb, short_view, &score);
        check(status == DEPS_OUT_OF_MEMORY && score == -42 && short_view.used == mark,
              "one byte short rewinds and leaves score unchanged");
    }
    check(distance(large.view(), view(sa), la, small.view(), view(sb), lb, arena, &score) == DEPS_OK,
          "exact capacity succeeds after failure");
    checks.near(score, expected, 1, "exact capacity score");
    check(arena.used == mark && arena.peak == arena.capacity &&
          std::all_of(prefix, prefix + mark, [](auto x) { return x == 0xCD; }), "preserve earlier borrow on rewind");
    scratch_rewind(&arena, 0);

    scratch_arena reused;
    check(scratch.reserve_index(lb.bytes, reused) == DEPS_OK && reused.data == arena.data &&
          reused.capacity == arena.capacity && !reused.used && !reused.peak, "smaller reserve reuses and resets");
    merge_score::Layout invalid = la;
    check(merge_score::measure(SIZE_MAX, invalid) == DEPS_OUT_OF_MEMORY && invalid.bytes == la.bytes,
          "reject unrepresentable layout");
    check(merge_score::measure(0, invalid) == DEPS_NO_RESULT && invalid.bytes == la.bytes, "missing triangles");
    check(distance({}, {}, {}, {}, {}, {}, reused, &score) == DEPS_OK &&
          score == std::numeric_limits<double>::max() && !reused.used && !reused.peak, "empty sample sentinel");
    check(scratch.reserve_index(SIZE_MAX, reused) == DEPS_OUT_OF_MEMORY && reused.data == arena.data,
          "failed reserve preserves backing");
}

void check_witness()
{
    Mesh a, b;
    a.add({}, {}, {});
    b.add({}, {}, {});
    b.add({10, 0, 0}, {10, 0, 0}, {10, 0, 0});
    const auto la = layout(a), lb = layout(b);
    const Samples sa{{{0, 0, 1}, 0}, {{0, 0, 0}, 0}, {{0, 0, -1}, 0},
                     {{10, 0, 0}, 0}, {{10, 0, 2}, 0}, {{10, 0, -2}, 0}};
    const Samples sb{{{0, 0, 0}, 0}, {{0, 0, 3}, 0}};
    MergeScoreScratch scratch;
    scratch_arena arena;
    check(scratch.reserve_index(std::max(la.bytes, lb.bytes), arena) == DEPS_OK, "witness reserve");
    for (size_t count = 1; count <= sa.size(); ++count) {
        double score = -42;
        auto rows_a = view(sa), rows_b = view(sb);
        rows_a.count = count;
        rows_b.count = 1;
        // Raise the bound, record a hit, reuse at equality, then miss and
        // find the other triangle. Its ID must not carry into the next tree.
        check(merge_score::distance(a.view(), rows_a, la, b.view(), rows_b, lb, arena, &score) == DEPS_OK &&
              score == (count < 5 ? 1 : 2) && !arena.used, "witness prefix and reset");
    }
    double score = -42;
    check(merge_score::distance(a.view(), view(sa), la, b.view(), view(sb), lb, arena, &score) == DEPS_OK &&
          score == 3 && !arena.used, "witness cannot hide a raised second-pass bound");
}

int run_checks()
{
    Comparisons checks;
    check_known(checks);
    check_witness();
    Random rng;
    MergeScoreScratch scratch;
    const size_t sizes[] = {1, 2, 4, 5, 7, 8, 9, 15, 16, 17, 31, 33, 97};
    size_t pairs = 0;
    for (double scale : {0x1p-20, 1.0, 0x1p20}) {
        for (size_t i = 0; i < std::size(sizes); ++i) {
            const auto a = varied(rng, sizes[i], scale, 64), b = varied(rng, sizes[std::size(sizes) - 1 - i], scale, -16);
            const auto sa = queries(rng, a, scale), sb = queries(rng, b, scale);
            const double ab = check_queries(b, sa, scale, checks), ba = check_queries(a, sb, scale, checks);
            const auto la = layout(a), lb = layout(b);
            scratch_arena arena;
            check(scratch.reserve_index(std::max(la.bytes, lb.bytes), arena) == DEPS_OK, "pair reserve");
            for (bool reverse : {false, true}) {
                double score = -42;
                const auto status = reverse ? merge_score::distance(b.view(), view(sb), lb, a.view(), view(sa), la, arena, &score)
                                            : merge_score::distance(a.view(), view(sa), la, b.view(), view(sb), lb, arena, &score);
                check(status == DEPS_OK && !arena.used, "varied score and rewind");
                checks.near(score, std::max(ab, ba), scale, "varied two-direction score");
                ++pairs;
            }
        }
    }
    const auto a = varied(rng, 33, 1, 0), b = varied(rng, 1, 1, 0);
    const auto sa = queries(rng, a, 1), sb = queries(rng, b, 1);
    const double ab = check_queries(b, sa, 1, checks), ba = check_queries(a, sb, 1, checks);
    check_arena(a, b, sa, sb, std::max(ab, ba), checks);

    std::printf("PASS: %zu distance comparisons, %zu varied pair calls, long double mantissa %d bits, "
                "max absolute error / scale %.9g\n", checks.count, pairs,
                std::numeric_limits<long double>::digits, checks.largest_error_per_scale);
    return 0;
}

} // namespace

int main() { return run_checks(); }
