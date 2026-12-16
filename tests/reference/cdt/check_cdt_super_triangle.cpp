#include "cdt_super_triangle.h"
#include "Triangulation.h"

#include <array>
#include <bit>
#include <cmath>
#include <cstdint>
#include <cstdio>
#include <cstdlib>
#include <limits>

extern "C" int cdt_super_bounds_c99(const deps_xy *, size_t, cdt_bulk_box *);
extern "C" int cdt_super_triangle_c99(cdt_bulk_box, deps_xy *);

namespace {
struct SeedReady {};

// Stop pinned CDT after seed construction, before topology or predicates can
// reject the test input. AsProvided initializes its locator at that boundary.
struct StopAtSeed {
    using Points = std::vector<CDT::V2d<double>>;
    void initialize(const Points &) { throw SeedReady{}; }
    void addPoint(CDT::VertInd, const Points &) { std::abort(); }
    bool empty() const { std::abort(); }
    CDT::VertInd nearPoint(const CDT::V2d<double> &, const Points &) const { std::abort(); }
};

bool same(double a, double b)
{
    return std::bit_cast<uint64_t>(a) == std::bit_cast<uint64_t>(b);
}

bool same(cdt_bulk_box a, cdt_bulk_box b)
{
    return same(a.min[0], b.min[0]) && same(a.min[1], b.min[1]) &&
           same(a.max[0], b.max[0]) && same(a.max[1], b.max[1]);
}

bool check(const deps_xy *points, size_t count, unsigned &radius_growth)
{
    CDT::Box2d<double> bounds;
    for (size_t i = 0; i < count; ++i) bounds.envelopPoint(points[i].x, points[i].y);
    const cdt_bulk_box expected = {{bounds.min.x, bounds.min.y}, {bounds.max.x, bounds.max.y}};
    cdt_bulk_box box;
    if (!cdt_super_bounds_c99(points, count, &box) || !same(box, expected)) return false;

    CDT::Triangulation<double, StopAtSeed> pin(CDT::VertexInsertionOrder::AsProvided);
    try {
        pin.insertVertices(points, points + count, [](const deps_xy &p) { return p.x; },
                                                   [](const deps_xy &p) { return p.y; });
        return false;
    } catch (const SeedReady &) {
        if (pin.vertices.size() != 3 || pin.triangles.size() != 1) return false;
    }
    deps_xy seed[3];
    if (!cdt_super_triangle_c99(box, seed)) return false;
    const double cy = (box.min[1] + box.max[1]) / 2.;
    const double initial_radius = std::max(1., 2. * std::max(box.max[0] - box.min[0], box.max[1] - box.min[1]));
    radius_growth += cy <= cy - initial_radius;
    for (unsigned i = 0; i < 3; ++i) {
        if (!same(seed[i].x, pin.vertices[i].x) || !same(seed[i].y, pin.vertices[i].y)) {
            std::fprintf(stderr, "seed %u: (%a, %a) vs (%a, %a)\n", i, seed[i].x, seed[i].y,
                         pin.vertices[i].x, pin.vertices[i].y);
            return false;
        }
    }
    return true;
}

uint32_t next(uint32_t &state)
{
    state ^= state << 13;
    state ^= state >> 17;
    state ^= state << 5;
    return state;
}
}

int main()
{
    constexpr double sub = std::numeric_limits<double>::denorm_min();
    const double down = std::nextafter(.5, 0.);
    const double up = std::nextafter(.5, 1.);
    const deps_xy cases[][3] = {
        {{0., 0.}, {-0., -0.}, {0., -0.}}, {{-0., 0.}, {0., -0.}, {-0., 0.}},
        {{-sub, sub}, {sub, -sub}, {-0., 0.}},
        {{0., 0.}, {down, 0.}, {0., down}}, {{0., 0.}, {0., .5}, {.5, 0.}}, {{0., 0.}, {up, 0.}, {0., up}},
        {{-1., 0x1p54}, {0., 0x1p54}, {1., 0x1p54}}, {{0., -0x1p1000}, {1., -0x1p1000}, {0., -0x1p1000}},
        {{-0x1p1019, -1.}, {0x1p1019, 1.}, {0., 0.}},
    };
    unsigned growth = 0;
    for (const auto &points : cases) {
        if (!check(points, std::size(points), growth)) {
            std::fprintf(stderr, "CDT super-triangle boundary case %td failed\n", &points - cases);
            return 1;
        }
    }
    uint32_t state = 0x4fc40dcdu;
    constexpr unsigned trials = 50000;
    for (unsigned i = 0; i < trials; ++i) {
        std::array<deps_xy, 16> points;
        const unsigned count = 1 + next(state) % points.size();
        const int exp_x = int(next(state) % 2001) - 1000, exp_y = int(next(state) % 2001) - 1000;
        for (unsigned j = 0; j < count; ++j) {
            points[j] = {std::ldexp((int(next(state) % 2049) - 1024) / 1024., exp_x),
                         std::ldexp((int(next(state) % 2049) - 1024) / 1024., exp_y)};
        }
        if (!check(points.data(), count, growth)) {
            std::fprintf(stderr, "CDT super-triangle generated case %u failed\n", i);
            return 1;
        }
    }

    const double inf = std::numeric_limits<double>::infinity(), nan = std::numeric_limits<double>::quiet_NaN();
    const cdt_bulk_box sentinel = {{-0., 1.}, {2., 3.}};
    for (const auto bad : {inf, -inf, nan}) {
        for (const auto points : {std::array<deps_xy, 2>{{{5., -1.}, {bad, 0.}}},
                                  std::array<deps_xy, 2>{{{5., -1.}, {0., bad}}}}) {
            cdt_bulk_box box = sentinel;
            if (cdt_super_bounds_c99(points.data(), points.size(), &box) || !same(box, sentinel)) return 1;
        }
    }
    if (growth < 2) return 1;
    std::printf("CDT super-triangle: %zu bit-exact bounds and seeds (%u radius corrections); 6 non-finite inputs rejected\n",
                trials + std::size(cases), growth);
}
