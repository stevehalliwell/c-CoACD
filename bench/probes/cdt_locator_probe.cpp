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
    try {
        using Point = CDT::V2d<double>;
#ifdef COACD_CDT_ARENA_LOCATOR
        cdt_cap_scratch arena{static_cast<unsigned char *>(scratch), bytes, 0, 0};
        cdt_arena_rows<Point> rows{&arena};
#else
        (void)scratch;
        (void)bytes;
        std::vector<Point> rows;
#endif
        rows.reserve(count);
        for (size_t i = 0; i < initial; ++i) rows.push_back({points[i].x, points[i].y});
        CDT::LocatorKDTree<double> locator;
        locator.initialize(rows);
        for (size_t i = initial; i < count; ++i) {
            rows.push_back({points[i].x, points[i].y});
            locator.addPoint(static_cast<CDT::VertInd>(i), rows);
        }
        for (size_t i = 0; i < query_count; ++i)
            ids[i] = locator.nearPoint({queries[i].x, queries[i].y}, rows);
        return true;
    } catch (const std::bad_alloc &) {
        return false;
    }
}
