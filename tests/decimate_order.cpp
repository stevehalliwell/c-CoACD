#include "decimate_scratch.h"
#include "hull_workspace.h"
#include "process.h"

#include <bit>
#include <cmath>
#include <cstdint>
#include <cstdio>
#include <numbers>
#include <string_view>

#define CHECK(x) do { if (!(x)) { std::fprintf(stderr, "%s:%d: %s\n", __FILE__, __LINE__, #x); return false; } } while (0)

namespace {
using namespace coacd;

Model octahedron(double x)
{
    Model mesh;
    mesh.points = {{x + 1, 0, 0}, {x - 1, 0, 0}, {x, 1, 0},
                   {x, -1, 0}, {x, 0, 1}, {x, 0, -1}};
    mesh.triangles = {{4, 0, 2}, {4, 2, 1}, {4, 1, 3}, {4, 3, 0},
                      {5, 2, 0}, {5, 1, 2}, {5, 3, 1}, {5, 0, 3}};
    return mesh;
}

Model bipyramid(int ring)
{
    Model mesh;
    mesh.points = {{0, 0, 1}, {0, 0, -1}};
    for (int i = 0; i < ring; ++i)
    {
        const double angle = (2 * std::numbers::pi * i) / ring;
        mesh.points.push_back({std::cos(angle), std::sin(angle), 0});
        const int a = 2 + i, b = 2 + (i + 1) % ring;
        mesh.triangles.push_back({0, a, b});
        mesh.triangles.push_back({1, b, a});
    }
    return mesh;
}

bool same_mesh(const Model &a, const Model &b)
{
    if (a.points.size() != b.points.size() || a.triangles != b.triangles) return false;
    for (size_t i = 0; i < a.points.size(); ++i)
        for (size_t j = 0; j < 3; ++j)
            if (std::bit_cast<uint64_t>(a.points[i][j]) != std::bit_cast<uint64_t>(b.points[i][j])) return false;
    return true;
}

void dump_mesh(const Model &mesh)
{
    std::printf("mesh %zu %zu\n", mesh.points.size(), mesh.triangles.size());
    for (const auto &point : mesh.points)
        for (double x : point) std::printf("%016llx\n", static_cast<unsigned long long>(std::bit_cast<uint64_t>(x)));
    for (const auto &face : mesh.triangles)
        std::printf("%d %d %d\n", face[0], face[1], face[2]);
}

bool check_scratch(size_t ids, size_t edges)
{
    using namespace decimate_detail;
    const size_t bytes = scratch_bytes(ids, edges);
    alignas(std::max_align_t) unsigned char storage[1024];
    CHECK(bytes < sizeof(storage));
    scratch_arena arena = {storage + 1, bytes, 0, 0};
    auto *flags = take<unsigned char>(arena, ids);
    flags[0] = 7;
    const size_t mark = arena.used;
    size_t peak;
    {
        auto *rows = take<EdgeCost>(arena, edges);
        rows[0] = {1.0, 2, 0};
        peak = arena.peak;
        try {
            (void)take<vec3d>(arena, ids);
            CHECK(false);
        } catch (const std::bad_alloc &) {
            CHECK(arena.used == peak && arena.peak == peak && rows[0].first == 2);
        }
    }
    CHECK(scratch_rewind(&arena, mark));
    {
        auto *points = take<vec3d>(arena, ids);
        points[ids - 1] = {0, 1, 2};
        CHECK(flags[0] == 7 && arena.peak == std::max(peak, arena.used));
    }
    peak = arena.peak;
    CHECK(scratch_rewind(&arena, 0));
    CHECK(take<unsigned char>(arena, ids) == storage + 1 && arena.used == mark && arena.peak == peak);
    try {
        (void)scratch_bytes(SIZE_MAX, edges);
        CHECK(false);
    } catch (const std::bad_alloc &) {}
    try {
        (void)scratch_bytes(ids, SIZE_MAX);
        CHECK(false);
    } catch (const std::bad_alloc &) {}
    return true;
}

bool check_order(bool dump)
{
    HullScratch hull;
    const auto input = octahedron(0);
    Model expected_box;
    const vec3d corners[] = {{-1, -1, -1}, {0.5, 0.5, 1}};
    ComputeApxPoints(corners, expected_box, "box", hull);
    Model tetra;
    tetra.points = {{0, 0, 0}, {1, 0, 0}, {0, 1, 0}, {0, 0, 1}};
    tetra.triangles = {{0, 2, 1}, {0, 1, 3}, {0, 3, 2}, {1, 2, 3}};
    constexpr int ring = 1536; // Edge rows alone exceed the retained slab limit.
    const auto large_input = bipyramid(ring);

    for (const std::string mode : {"box", "ch"})
    {
        auto no_op = input, one = input, two = input;
        DecimateCH(no_op, 6, mode, hull);
        DecimateCH(one, 5, mode, hull);
        DecimateCH(two, 4, mode, hull);
        CHECK(same_mesh(no_op, input));
        CHECK(one.points.size() == (mode == "box" ? 8 : 5) && !one.triangles.empty());
        CHECK(two.points.size() == (mode == "box" ? 8 : 4) && !two.triangles.empty());
        if (mode == "box") CHECK(same_mesh(one, expected_box)); // Equal cost selects endpoints (2, 0).
        CHECK(!same_mesh(one, two));

        auto large = large_input;
        DecimateCH(large, ring + 1, mode, hull);
        CHECK(!large.triangles.empty());
        if (mode == "box") CHECK(large.points.size() == 8);
        else CHECK(large.points.size() > input.points.size() && large.points.size() <= ring + 1);

        Params params;
        params.apx_mode = mode;
        params.max_ch_vertex = 5;
        auto translated = octahedron(10);
        std::vector<Model> batch{input, tetra, translated, input};
        DecimateConvexHulls(batch, params, hull);
        DecimateCH(translated, 5, mode, hull);
        CHECK(same_mesh(batch[0], one) && same_mesh(batch[1], tetra));
        CHECK(same_mesh(batch[2], translated) && same_mesh(batch[3], one));
        if (dump)
        {
            for (const auto *mesh : {&no_op, &one, &two, &large}) dump_mesh(*mesh);
            for (const auto &mesh : batch) dump_mesh(mesh);
        }
    }
    return true;
}
}

int main(int argc, char **argv)
{
    coacd::set_log_level("off");
    const bool dump = argc == 2 && std::string_view(argv[1]) == "--dump";
    return check_scratch(7, 12) && check_scratch(31, 1) && check_order(dump) ? 0 : 1;
}
