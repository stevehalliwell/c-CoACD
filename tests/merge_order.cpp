#include "process.h"
#include "hull_workspace.h"
#include "merge_cost_rows.h"

#include <array>
#include <bit>
#include <cstdint>
#include <cstdio>
#include <string_view>

namespace {
using namespace coacd;
using Words = std::vector<uint64_t>;

Model box(double x, HullScratch &hull)
{
    Model source, result;
    source.points = {{x, 0, 0}, {x + 1, 1, 1}};
    source.ComputeAPX(result, "box", hull);
    return result;
}

void record(Words &words, const std::vector<Model> &meshes)
{
    words.push_back(meshes.size());
    for (const auto &mesh : meshes) {
        words.push_back(mesh.points.size());
        for (auto p : mesh.points)
            for (double x : p) words.push_back(std::bit_cast<uint64_t>(x));
        words.push_back(mesh.triangles.size());
        for (auto t : mesh.triangles)
            for (int i : t) words.push_back(static_cast<uint32_t>(i));
    }
}

bool check_packed_indexing()
{
    using merge_detail::decode_pair;
    using merge_detail::packed_count;
    constexpr std::int32_t max_entries = 2147450880; // 65,536 hulls.
    constexpr std::size_t unlimited = (std::numeric_limits<std::size_t>::max)();
    std::int32_t count = -1;
    if (!packed_count(0, 0, count) || count != 0 || !packed_count(1, 0, count) || count != 0 ||
        !packed_count(2, 1, count) || count != 1 || packed_count(2, 0, count) || count != 1 ||
        !packed_count(65536, max_entries, count) || count != max_entries ||
        packed_count(65536, max_entries - 1, count) || packed_count(65537, unlimited, count) ||
        packed_count(unlimited, unlimited, count) || count != max_entries) return false;

    // Visit both ends of every supported row without allocating any matrix.
    std::int32_t start = 0;
    for (std::int32_t row = 1; row < 65536; ++row)
    {
        const auto first = decode_pair(start);
        const auto last = decode_pair(start + row - 1);
        if (first.row != std::size_t(row) || first.column != 0 ||
            last.row != std::size_t(row) || last.column != std::size_t(row - 1)) return false;
        start += row;
    }
    const auto before_overflow = decode_pair(268435455);
    const auto after_overflow = decode_pair(268435456);
    return start == max_entries && before_overflow.row == 23170 && before_overflow.column == 22590 &&
           after_overflow.row == 23170 && after_overflow.column == 22591;
}

bool check_cost_rows()
{
    const std::array unavailable{INF, std::numeric_limits<double>::quiet_NaN()};
    const auto absent = merge_detail::find_minimum(unavailable);
    const auto empty = merge_detail::find_minimum({});
    const std::array ties{INF, -0., 0.};
    const auto first = merge_detail::find_minimum(ties);
    if (absent.index != -1 || absent.cost != INF || empty.index != -1 || empty.cost != INF ||
        first.index != 1 || std::bit_cast<uint64_t>(first.cost) != std::bit_cast<uint64_t>(-0.)) return false;

    // Five hulls: remove row 2 and keep the host's refreshed cost (2,1).
    // Check replacement from (4,0) and (4,3), including the skipped (4,2).
    const std::array before{110., 20., 121., 30., 131., 32., 40., 41., 42., 43.};
    auto rows = before;
    const std::array expected{110., 40., 121., 30., 131., 43., 40., 41., 42., 43.};
    if (merge_detail::compact_swap_back(rows, 4, 2, 1) != 6 || rows != expected) return false;
    rows = before;
    return merge_detail::compact_swap_back(rows, 4, 4, 1) == 6 && rows == before;
}

enum class Layout { regular, tied, burst, middle_swap };

struct Case {
    const char *mode;
    int cap;
    double threshold, gate;
    size_t expected;
    Layout layout = Layout::regular;
};

bool run(const Case &c, Words &words, MergeScoreScratch &scores, HullScratch &hull)
{
    Params params;
    params.apx_mode = c.mode;
    params.seed = 7;
    params.resolution = 100;
    params.max_convex_hull = c.cap;
    params.threshold = c.threshold;
    std::vector<Model> cvxs;
    if (c.layout == Layout::middle_swap) {
        for (double x : {10., 0., 0., 12., 11.}) cvxs.push_back(box(x, hull));
    } else {
        for (int i = 0; i < 4; ++i) cvxs.push_back(box(c.layout == Layout::tied ? 0 : i, hull));
    }
    auto originals = cvxs;
    if (c.layout == Layout::tied || c.layout == Layout::middle_swap) {
        // Distinguish backing parts without changing scored faces or vertices.
        for (size_t i = 0; i < originals.size(); ++i) originals[i].points.push_back({10. + i, 0, 0});
    }
    if (c.layout == Layout::burst) {
        // Spill on oversized joins and grow retained rows on a later smaller join.
        // Only hull input grows; the original meshes still have real faces.
        const auto spill_point = cvxs[2].points.front();
        const auto grow_point = cvxs[3].points.front();
        cvxs[2].points.resize(3000, spill_point);
        cvxs[3].points.resize(16, grow_point);
    }

    random_engine.seed(51);
    OutputRange range;
    MergeConvexHulls(originals, cvxs, params, scores, hull, c.gate, &range);
    if (cvxs.size() != c.expected || originals.size() != cvxs.size()) return false;
    if (c.layout == Layout::tied) {
        // Strict first minimum is (1,0); swap-back next makes (2,1) join parts 2 and 3.
        if (originals[0].points.size() != 18 || originals[1].points.size() != 18 ||
            originals[0].points[8][0] != 11 || originals[0].points[17][0] != 10 ||
            originals[1].points[8][0] != 12 || originals[1].points[17][0] != 13 ||
            range.hull_min != 2 || range.hull_max != 2 || range.threshold_end <= c.threshold) return false;
    }
    if (c.layout == Layout::middle_swap && (originals[1].points.size() != 18 ||
        originals[1].points[8][0] != 12 || originals[1].points[17][0] != 11)) return false;
    if (c.threshold == 10 && !(range.threshold_begin > 0)) return false;

    words.push_back(std::bit_cast<uint64_t>(range.threshold_begin));
    words.push_back(std::bit_cast<uint64_t>(range.threshold_end));
    words.push_back(static_cast<uint32_t>(range.hull_min));
    words.push_back(static_cast<uint32_t>(range.hull_max));
    for (int i = 0; i < 4; ++i) words.push_back(random_engine());
    record(words, cvxs);
    record(words, originals);
    return true;
}
}

int main(int argc, char **argv)
{
    using namespace coacd;
    set_log_level("off");
    if (!check_packed_indexing() || !check_cost_rows()) {
        std::fprintf(stderr, "Packed merge indexing or costs failed\n");
        return 1;
    }
    MergeScoreScratch scores;
    HullScratch hull;
    constexpr Case cases[] = {
        {"ch", 2, 0., 0.01, 2, Layout::tied}, // Equal scores, cap forces then stops merges.
        {"ch", 1, 10., 0.01, 1},             // Threshold allows merges and updates lower bound.
        {"ch", 1, 0., 0., 4},                // Exact distance gate boundary: all pairs excluded.
        {"box", 1, 0., 1.01, 1, Layout::burst}, // Burst and subsequent smaller joins.
        {"box", -1, -1., 0.01, 4},           // No cap: finite scores but stop on threshold.
        {"box", 2, 0., 0.01, 2, Layout::middle_swap}, // First minimum (2,1), move last hull to 2.
    };
    for (size_t i = 0; i < std::size(cases); ++i) {
        const auto &c = cases[i];
        MergeScoreScratch fresh_scores;
        HullScratch fresh_hull;
        Words reused, fresh;
        if (!run(c, reused, scores, hull) || !run(c, fresh, fresh_scores, fresh_hull) || reused != fresh) {
            std::fprintf(stderr, "Merge case %zu failed\n", i);
            return 1;
        }
        if (argc == 2 && std::string_view(argv[1]) == "--dump") {
            std::printf("case %zu\n", i);
            for (uint64_t word : reused) std::printf("%016llx\n", static_cast<unsigned long long>(word));
        }
    }
    return 0;
}
