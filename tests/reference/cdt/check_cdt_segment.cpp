#include "cdt_segment.h"
#include "Triangulation.h"

#include <bit>
#include <cmath>
#include <cstdint>
#include <cstdio>
#include <limits>
#include <utility>

extern "C" cdt_point2 cdt_crossing_c99(cdt_point2, cdt_point2, cdt_point2, cdt_point2);
extern "C" double cdt_tolerance_c99(cdt_point2, cdt_point2);
extern "C" int cdt_side_c99(cdt_point2, cdt_point2, cdt_point2, double);

namespace {
CDT::V2d<double> point(cdt_point2 p) { return {p.x, p.y}; }

bool bits(double a, double b)
{
    return std::bit_cast<uint64_t>(a) == std::bit_cast<uint64_t>(b);
}

unsigned next(unsigned &state)
{
    state ^= state << 13;
    state ^= state >> 17;
    state ^= state << 5;
    return state;
}

bool side_matches(cdt_point2 a, cdt_point2 b, cdt_point2 p, double tolerance)
{
    const auto side = CDT::locatePointLine(point(p), point(a), point(b), tolerance);
    const int expected = side == CDT::PtLineLocation::Left ? 1 : side == CDT::PtLineLocation::Right ? -1 : 0;
    return cdt_side_c99(a, b, p, tolerance) == expected;
}
}

int main()
{
    const double near4 = std::nextafter(4., 0.);
    const cdt_point2 directions[][2] = {
        {{1, 1}, {5, -6}}, {{5, 6}, {1, -1}}, {{1, 6}, {5, -1}},
        {{1, 1}, {1, -1}}, {{4, 4}, {4, near4}}, {{0, 1}, {1, 0}},
    };
    unsigned choices[3] = {}, ties = 0, state = 0x2830ab7u;
    constexpr unsigned trials = 120000;
    for (unsigned i = 0; i < trials; ++i) {
        const unsigned family = i % 6;
        const cdt_point2 u = directions[family][0], v = directions[family][1];
        const int exp_x = int(next(state) % 601) - 300;
        const int exp_y = int(next(state) % 601) - 300;
        // Keep centered, equal lengths for the exact tie and near-parallel
        // families so translation does not round away the direction.
        const cdt_point2 center = family == 3 || family == 4 ? cdt_point2{0, 0} :
            cdt_point2{(int(next(state) % 128)-64) / 16., (int(next(state) % 128)-64) / 16.};
        const auto at = [&](cdt_point2 d, double t) {
            return cdt_point2{std::ldexp(center.x + d.x * t, exp_x), std::ldexp(center.y + d.y * t, exp_y)};
        };
        const auto length = [&] { return family == 3 || family == 4 ? 1. : (1 + next(state) % 16) / 8.; };
        cdt_point2 a = at(u, -length()), b = at(u, length());
        cdt_point2 c = at(v, -length()), d = at(v, length());
        if (i & 1) std::swap(a, b);
        if (i & 2) std::swap(c, d);
        const auto expected = CDT::detail::intersectionPosition(point(a), point(b), point(c), point(d));
        const auto actual = cdt_crossing_c99(a, b, c, d);
        const double tolerance = 5e-17 * CDT::distance(point(a), point(b));
        if (!std::isfinite(expected.x) || !std::isfinite(expected.y) || !bits(actual.x, expected.x) ||
            !bits(actual.y, expected.y) || !bits(cdt_tolerance_c99(a, b), tolerance) ||
            !side_matches(a, b, c, tolerance) || !side_matches(a, b, d, tolerance)) {
            std::fprintf(stderr, "CDT crossing or tolerance changed on case %u: (%a,%a) vs (%a,%a)\n",
                         i, actual.x, actual.y, expected.x, expected.y);
            return 1;
        }
        const double ax = std::fabs(a.x - b.x), ay = std::fabs(a.y - b.y);
        const double cx = std::fabs(c.x - d.x), cy = std::fabs(c.y - d.y);
        ++choices[unsigned(ax < cx) + unsigned(ay < cy)];
        ties += ax == cx || ay == cy;
    }
    constexpr cdt_point2 a{0, 0}, b{1, 0};
    const double tolerance = cdt_tolerance_c99(a, b);
    const double low = std::nextafter(tolerance, 0.);
    const double high = std::nextafter(tolerance, std::numeric_limits<double>::infinity());
    for (double y : {0., -0., low, -low, tolerance, -tolerance, high, -high}) {
        if (!side_matches(a, b, {0, y}, tolerance)) return 1;
    }
    if (!choices[0] || !choices[1] || !choices[2] || !ties) return 1;
    std::printf("CDT segment: %u bit-exact crossings (%u same-segment, %u mixed, %u ties), tolerance and sides match\n",
                trials, choices[0] + choices[2], choices[1], ties);
}
