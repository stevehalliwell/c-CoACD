// Reference traversal from CDT Triangulation.hpp at the pinned revision.
// SPDX-License-Identifier: MPL-2.0
#include "cdt_constraint_fan.h"
#include "CDTUtils.h"

#include <array>
#include <cmath>
#include <cstdio>

extern "C" int fan_edge_c99(const cdt_triangle_row *, unsigned, unsigned, unsigned);
extern "C" cdt_fan_hit fan_intersect_c99(const cdt_triangle_row *, const cdt_point2 *, unsigned,
                                         unsigned, cdt_point2, double);
extern "C" void fan_pivot_c99(cdt_triangle_row *, unsigned *, unsigned);

namespace {
constexpr unsigned count = 8;
constexpr unsigned center = count;
using PinnedRows = std::array<CDT::Triangle, count>;
using Points = std::array<cdt_point2, count + 1>;

cdt_fan_hit pinned_hit(const PinnedRows &rows, const Points &points, unsigned start,
                       cdt_point2 query, double tolerance)
{
    const auto point = [&](unsigned id) { return CDT::V2d<double>(points[id].x, points[id].y); };
    const auto a = point(center);
    const CDT::V2d<double> b(query.x, query.y);
    unsigned t = start;
    do {
        const auto &row = rows[t];
        const auto slot = CDT::vertexInd(row.vertices, center);
        const unsigned p2 = row.vertices[CDT::ccw(slot)];
        const double o2 = CDT::orient2D(point(p2), a, b);
        if (CDT::classifyOrientation(o2) == CDT::PtLineLocation::Right) {
            const unsigned p1 = row.vertices[CDT::cw(slot)];
            const double o1 = CDT::orient2D(point(p1), a, b);
            const auto side = CDT::classifyOrientation(o1);
            if (side == CDT::PtLineLocation::OnLine) return {UINT_MAX, p1, p1};
            if (side == CDT::PtLineLocation::Left) {
                if (tolerance) {
                    const bool nearer = std::abs(o1) <= std::abs(o2);
                    if (CDT::classifyOrientation(nearer ? o1 : o2, tolerance) == CDT::PtLineLocation::OnLine) {
                        const unsigned v = nearer ? p1 : p2;
                        return {UINT_MAX, v, v};
                    }
                }
                return {t, p1, p2};
            }
        }
        t = row.next(center).first;
    } while (t != start);
    return {UINT_MAX, UINT_MAX, UINT_MAX};
}

bool pinned_has_edge(const PinnedRows &rows, unsigned start, unsigned target)
{
    unsigned t = start;
    do {
        const auto [next, vertex] = rows[t].next(center);
        if (vertex == target) return true;
        t = next;
    } while (t != start);
    return false;
}

bool same(cdt_fan_hit a, cdt_fan_hit b)
{
    return a.triangle == b.triangle && a.left == b.left && a.right == b.right;
}
}

int main()
{
    std::array<cdt_triangle_row, count> rows;
    PinnedRows pinned;
    const Points points{{{4, 0}, {3, 3}, {0, 4}, {-3, 3}, {-4, 0}, {-3, -3}, {0, -4}, {3, -3}, {0, 0}}};
    unsigned inside = 0, split = 0, decline = 0;
    for (unsigned rotation = 0; rotation < 3; ++rotation) {
        for (unsigned i = 0; i < count; ++i) {
            const unsigned next = (i+1)%count, previous = (i+count-1)%count;
            const unsigned slot = (i + rotation) % 3;
            auto &row = rows[i];
            row.vertices[slot] = center;
            row.vertices[(slot+1)%3] = i;
            row.vertices[(slot+2)%3] = next;
            row.neighbors[slot] = previous;
            row.neighbors[(slot+1)%3] = UINT_MAX;
            row.neighbors[(slot+2)%3] = next;
            pinned[i] = CDT::Triangle({row.vertices[0], row.vertices[1], row.vertices[2]},
                                      {row.neighbors[0], row.neighbors[1], row.neighbors[2]});
        }
        for (unsigned start = 0; start < count; ++start) {
            for (unsigned target = 0; target <= count + 1; ++target) {
                if (bool(fan_edge_c99(rows.data(), start, center, target)) != pinned_has_edge(pinned, start, target))
                    return 1;
            }
            std::array<unsigned, count + 1> adjacent{};
            adjacent[center] = start;
            fan_pivot_c99(rows.data(), adjacent.data(), center);
            if (adjacent[center] != pinned[start].next(center).first) return 1;

            // The ray (7,3) gives determinants +12 and -12. At tolerance 12
            // the pinned left wins; one ULP below 12 still crosses triangle 0.
            if (!same(fan_intersect_c99(rows.data(), points.data(), start, center, {7, 3}, 12),
                      {UINT_MAX, 1, 1}) ||
                !same(fan_intersect_c99(rows.data(), points.data(), start, center, {7, 3}, std::nextafter(12., 0.)),
                      {0, 1, 0})) return 1;
            for (int y = -20; y <= 20; ++y) {
                for (int x = -20; x <= 20; ++x) {
                    for (double tolerance : {0., 5e-17, 3., 10.}) {
                        const cdt_point2 query{double(x), double(y)};
                        const auto actual = fan_intersect_c99(rows.data(), points.data(), start, center, query, tolerance);
                        const auto expected = pinned_hit(pinned, points, start, query, tolerance);
                        if (!same(actual, expected)) {
                            std::fprintf(stderr, "Fan diverged at (%d,%d), start %u, rotation %u, tolerance %.17g\n",
                                         x, y, start, rotation, tolerance);
                            return 1;
                        }
                        inside += actual.triangle != UINT_MAX;
                        split += actual.triangle == UINT_MAX && actual.left != UINT_MAX;
                        decline += actual.left == UINT_MAX;
                    }
                }
            }
        }
    }
    if (!inside || !split || !decline) return 1;
    std::printf("CDT constraint fan: %u crossed, %u split, %u declined; 240 edge and 24 pivot checks passed\n",
                inside, split, decline);
}
