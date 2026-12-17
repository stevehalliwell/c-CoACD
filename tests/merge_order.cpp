#include "process.h"
#include "hull_workspace.h"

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

struct Case {
    const char *mode;
    int cap;
    double threshold, gate;
    size_t expected;
    bool tied = false, burst = false;
};

bool run(const Case &c, Words &words, ScoreScratch &scores, HullScratch &hull)
{
    Params params;
    params.apx_mode = c.mode;
    params.seed = 7;
    params.resolution = 100;
    params.max_convex_hull = c.cap;
    params.threshold = c.threshold;
    std::vector<Model> cvxs;
    for (int i = 0; i < 4; ++i) cvxs.push_back(box(c.tied ? 0 : i, hull));
    auto originals = cvxs;
    if (c.tied) {
        // Distinguish backing parts without changing scored faces or vertices.
        for (int i = 0; i < 4; ++i) originals[i].points.push_back({10. + i, 0, 0});
    }
    if (c.burst) {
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
    if (c.tied) {
        // Strict first minimum is (1,0); swap-back next makes (2,1) join parts 2 and 3.
        if (originals[0].points.size() != 18 || originals[1].points.size() != 18 ||
            originals[0].points[8][0] != 11 || originals[0].points[17][0] != 10 ||
            originals[1].points[8][0] != 12 || originals[1].points[17][0] != 13 ||
            range.hull_min != 2 || range.hull_max != 2 || range.threshold_end <= c.threshold) return false;
    }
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
    ScoreScratch scores;
    HullScratch hull;
    constexpr Case cases[] = {
        {"ch", 2, 0., 0.01, 2, true},       // Equal scores, cap forces then stops merges.
        {"ch", 1, 10., 0.01, 1},           // Threshold allows merges and updates lower bound.
        {"ch", 1, 0., 0., 4},              // Exact distance gate boundary: all pairs excluded.
        {"box", 1, 0., 1.01, 1, false, true}, // Burst and subsequent smaller joins.
        {"box", -1, -1., 0.01, 4},         // No cap: finite scores but stop on threshold.
    };
    for (size_t i = 0; i < std::size(cases); ++i) {
        const auto &c = cases[i];
        ScoreScratch fresh_scores;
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
