// Compile twice, with staged and pinned headers respectively. Same operations
// and query order in both builds; only point storage and locator type differ.
#include "cdt_locator_probe.h"

#ifdef COACD_CDT_ARENA_LOCATOR
#include "cdt_arena_rows.h"
#define CDT CoacdCdtCapArena
#define LOCATOR cdt_arena_locator_ids
#else
#define LOCATOR cdt_vendor_locator_ids
#endif
#include "LocatorKDTree.h"

bool LOCATOR(const deps_xy *points, size_t count, size_t initial,
    const deps_xy *queries, size_t query_count, unsigned *ids, void *scratch, size_t bytes)
{
    using Point = CDT::V2d<double>;
#ifdef COACD_CDT_ARENA_LOCATOR
    cdt_cap_scratch arena{static_cast<unsigned char *>(scratch), bytes, 0, 0};
    cdt_arena_rows<Point> rows{&arena};
    auto apply = [](auto operation) { return operation(); };
#else
    (void)scratch;
    (void)bytes;
    std::vector<Point> rows;
    auto apply = [](auto operation) { operation(); return true; };
#endif
    if (!apply([&] { return rows.reserve(count); })) return false;
    for (size_t i = 0; i < initial; ++i)
        if (!apply([&] { return rows.push_back({points[i].x, points[i].y}); })) return false;
    CDT::LocatorKDTree<double> locator;
    if (!apply([&] { return locator.initialize(rows); })) return false;
    for (size_t i = initial; i < count; ++i) {
        if (!apply([&] { return rows.push_back({points[i].x, points[i].y}); }) ||
            !apply([&] { return locator.addPoint(static_cast<CDT::VertInd>(i), rows); })) return false;
    }
    for (size_t i = 0; i < query_count; ++i) {
        const auto id = locator.nearPoint({queries[i].x, queries[i].y}, rows);
        if (id == CDT::noVertex) return false;
        ids[i] = id;
    }
    return true;
}
