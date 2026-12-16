#include "cdt_walk.h"
#include "Triangulation.h"

#include <cmath>
#include <cstdio>
#include <limits>
#include <map>
#include <vector>

extern "C" cdt_walk_hit walk_c99(const cdt_walk_point *, const cdt_triangle_row *, unsigned, cdt_walk_point);

namespace {
using Point = CDT::V2d<double>;

cdt_walk_hit pinned_walk(const std::vector<cdt_walk_point> &points, const std::vector<cdt_triangle_row> &rows,
                        unsigned triangle, Point query)
{
    const auto point = [&](unsigned id) { return Point(points[id].x, points[id].y); };
    CDT::detail::SplitMix64RandGen rng;
    bool found = false;
    while (!found) {
        const auto &row = rows[triangle];
        found = true;
        const unsigned offset = rng() % 3;
        for (unsigned i = 0; i != 3; ++i) {
            const unsigned side = (i + offset) % 3;
            const auto loc = CDT::locatePointLine(query, point(row.vertices[side]), point(row.vertices[(side + 1) % 3]));
            if (loc == CDT::PtLineLocation::Right && row.neighbors[side] != UINT_MAX) {
                found = false;
                triangle = row.neighbors[side];
                break;
            }
        }
    }
    const auto &row = rows[triangle];
    const auto loc = CDT::locatePointTriangle(query, point(row.vertices[0]), point(row.vertices[1]), point(row.vertices[2]));
    if (loc == CDT::PtTriLocation::Outside || loc == CDT::PtTriLocation::OnVertex) return {UINT_MAX, UINT_MAX};
    return {triangle, CDT::isOnEdge(loc) ? row.neighbors[CDT::edgeNeighbor(loc)] : UINT_MAX};
}

unsigned draw(unsigned &state)
{
    state ^= state << 13;
    state ^= state >> 17;
    state ^= state << 5;
    return state;
}
}

int main()
{
    constexpr unsigned side = 33;
    std::vector<cdt_walk_point> points;
    std::vector<cdt_triangle_row> rows;
    for (unsigned y = 0; y < side; ++y)
        for (unsigned x = 0; x < side; ++x)
            points.push_back({double(x), double(y)});
    for (unsigned y = 0; y < side - 1; ++y)
        for (unsigned x = 0; x < side - 1; ++x) {
            const auto a = y * side + x;
            rows.push_back({{a, a+1, a+side+1}, {UINT_MAX, UINT_MAX, UINT_MAX}});
            rows.push_back({{a, a+side+1, a+side}, {UINT_MAX, UINT_MAX, UINT_MAX}});
        }
    std::map<std::pair<unsigned, unsigned>, std::pair<unsigned, unsigned>> edges;
    for (unsigned t = 0; t < rows.size(); ++t)
        for (unsigned i = 0; i < 3; ++i) {
            const auto a = rows[t].vertices[i], b = rows[t].vertices[(i+1) % 3];
            const auto other = edges.find({b, a});
            if (other == edges.end()) edges[{a, b}] = {t, i};
            else {
                rows[t].neighbors[i] = other->second.first;
                rows[other->second.first].neighbors[other->second.second] = t;
                edges.erase(other);
            }
        }
    unsigned state = 0xab81d2b5u, declined = 0, on_shared = 0;
    constexpr unsigned trials = 100000;
    for (unsigned i = 0; i < trials; ++i) {
        const double x = int(draw(state) % 35) - 1;
        const double y = int(draw(state) % 35) - 1;
        cdt_walk_point query{x, y};
        switch (i % 6) {
        case 0: query = {x + 0.375, y + 0.125}; break;
        case 1: query = {x + 0.5, y + 0.5}; break;
        case 2: query = {x + 0.5, y}; break;
        case 3: query = {x, y + 0.5}; break;
        case 4: query = {x + 0.5, std::nextafter(y + 0.5, std::numeric_limits<double>::infinity())}; break;
        default: break;
        }
        const unsigned start = draw(state) % rows.size();
        const auto expected = pinned_walk(points, rows, start, Point(query.x, query.y));
        const auto actual = walk_c99(points.data(), rows.data(), start, query);
        if (actual.first != expected.first || actual.second != expected.second) {
            std::fprintf(stderr, "Walk hit changed on trial %u (start %u)\n", i, start);
            return 1;
        }
        declined += actual.first == UINT_MAX;
        on_shared += actual.second != UINT_MAX;
    }
    if (!declined || !on_shared || declined + on_shared == trials) return 1;
    std::printf("CDT walk: %u ordered hits match (%u declines, %u shared-edge hits)\n", trials, declined, on_shared);
}
