#include "process.h"
#include "hull_workspace.h"

#include <bit>
#include <cstdint>
#include <cstdio>
#include <string_view>

namespace {
coacd::Model box(double x, coacd::HullScratch &scratch)
{
    coacd::Model diagonal, result;
    diagonal.points = {{x, 0, 0}, {x + 1, 1, 1}};
    diagonal.ComputeAPX(result, "box", scratch);
    return result;
}

void hash_word(uint64_t &digest, uint64_t value)
{
    digest = (digest ^ value) * UINT64_C(1099511628211);
}

void hash_mesh(uint64_t &digest, const coacd::Model &mesh)
{
    hash_word(digest, mesh.points.size());
    for (auto point : mesh.points)
        for (double x : point) hash_word(digest, std::bit_cast<uint64_t>(x));
    hash_word(digest, mesh.triangles.size());
    for (auto face : mesh.triangles)
        for (int i : face) hash_word(digest, static_cast<uint32_t>(i));
}
}

int main(int argc, char **argv)
{
    using namespace coacd;
    set_log_level("off");
    HullScratch scratch;
    Params params;
    params.seed = 7;
    params.max_convex_hull = 1;
    params.max_ch_vertex = 6;
    params.threshold = 0.12;
    params.extrude_margin = 0.01;

    const auto left = box(0, scratch), right = box(1, scratch);
    std::vector<Model> originals{left, right};
    auto merged = originals, trimmed = originals, extruded = originals;
    auto scores = MergeScoreScratch{};
    OutputRange range;
    MergeConvexHulls(originals, merged, params, scores, scratch, 0.01, &range);
    DecimateConvexHulls(trimmed, params, scratch);
    ExtrudeConvexHulls(extruded, params, scratch);
    const bool active = merged.size() == 1 && merged[0].points.size() == 8 &&
        trimmed[0].points.size() <= 6 && trimmed[1].points.size() <= 6 &&
        extruded[0].points != left.points && extruded[1].points != right.points;

    uint64_t digest = UINT64_C(14695981039346656037);
    for (const auto *results : {&merged, &trimmed, &extruded, &originals}) {
        hash_word(digest, results->size());
        for (const auto &mesh : *results) hash_mesh(digest, mesh);
    }
    hash_word(digest, std::bit_cast<uint64_t>(range.threshold_begin));
    hash_word(digest, std::bit_cast<uint64_t>(range.threshold_end));
    hash_word(digest, static_cast<uint32_t>(range.hull_min));
    hash_word(digest, static_cast<uint32_t>(range.hull_max));
    if (!active || (argc == 2 && std::string_view(argv[1]) == "--digest"))
        std::printf("Finalize digest: %016llx\n", static_cast<unsigned long long>(digest));
    return active ? 0 : 1;
}
