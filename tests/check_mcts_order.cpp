#include "mcts.h"
#include "process.h"

#include <bit>
#include <cstdint>
#include <cstdio>
#include <string_view>

namespace {
coacd::Model prism()
{
    constexpr double loop[6][2] = {{0, 0}, {3, 0}, {3, 1}, {1, 1}, {1, 3}, {0, 3}};
    std::vector<coacd::vec3d> points;
    std::vector<coacd::vec3i> faces;
    for (double z : {0., 1.})
        for (const auto &p : loop) points.push_back({p[0], p[1], z});
    for (int i = 1; i <= 4; ++i) {
        faces.push_back({0, i + 1, i});
        faces.push_back({6, i + 6, i + 7});
    }
    for (int a = 0; a < 6; ++a) {
        const int b = (a + 1) % 6;
        faces.push_back({a, b, b + 6});
        faces.push_back({a, b + 6, a + 6});
    }
    coacd::Model mesh;
    mesh.Load(std::move(points), std::move(faces));
    return mesh;
}

void mix(uint64_t &hash, uint64_t word)
{
    hash = (hash ^ word) * UINT64_C(1099511628211);
}

void mix_plane(uint64_t &hash, const coacd::Plane &plane)
{
    for (double x : {plane.a, plane.b, plane.c, plane.d}) mix(hash, std::bit_cast<uint64_t>(x));
    mix(hash, plane.pFlag);
    for (const auto &p : {plane.p0, plane.p1, plane.p2})
        for (double x : p) mix(hash, std::bit_cast<uint64_t>(x));
}

struct Case { int seed, depth, visits; unsigned axes; };

uint64_t run(coacd::Model &mesh, const Case &c, coacd::ClipScratch &clip, coacd::MctsWorkspace &workspace, bool &split)
{
    coacd::Params params;
    params.mcts_nodes = 4;
    params.mcts_max_depth = c.depth;
    params.mcts_iteration = c.visits;
    params.cut_axes = c.axes;
    coacd::random_engine.seed(c.seed);
    coacd::Plane cut(0, 0, 0, 7);
    split = coacd::FindMctsCut(mesh, params, cut, clip, workspace);
    uint64_t digest = UINT64_C(14695981039346656037);
    mix(digest, split);
    mix_plane(digest, cut);
    mix(digest, workspace.best_path.size());
    for (const auto &plane : workspace.best_path) mix_plane(digest, plane);
    for (int i = 0; i < 4; ++i) mix(digest, coacd::random_engine());
    return digest;
}
}

int main(int argc, char **argv)
{
    coacd::ClipScratch scratch;
    coacd::MctsWorkspace workspace;
    auto mesh = prism();
    const auto original = mesh;
    uint64_t digest = UINT64_C(14695981039346656037);
    // Exhaust both tree reserve hints, then reuse the workspace for smaller searches.
    for (const Case c : {Case{0, 3, 80, coacd::CutX | coacd::CutY | coacd::CutZ},
                         Case{123, 12, 600, coacd::CutX | coacd::CutY},
                         Case{77, 1, 15, coacd::CutY}, Case{1, 2, 10, 0},
                         Case{123, 4, 260, coacd::CutX | coacd::CutY}, Case{0, 2, 3, coacd::CutZ}}) {
        coacd::ClipScratch fresh_clip;
        coacd::MctsWorkspace fresh;
        bool reused_split, fresh_split;
        const auto reused = run(mesh, c, scratch, workspace, reused_split);
        const auto first = run(mesh, c, fresh_clip, fresh, fresh_split);
        if (reused != first || reused_split != (c.axes != 0) || reused_split != fresh_split ||
            mesh.points != original.points || mesh.triangles != original.triangles ||
            !std::equal(std::begin(mesh.bbox), std::end(mesh.bbox), std::begin(original.bbox))) return 1;
        mix(digest, reused);
    }
    if (argc == 2 && std::string_view(argv[1]) == "--digest")
        std::printf("%016llx\n", static_cast<unsigned long long>(digest));
    return 0;
}
