#include "bvh.h"
#include "process.h"
#include "scratch_arena.h"

#include <algorithm>
#include <array>
#include <cstdio>
#include <iostream>
#include <limits>
#include <new>
#include <sstream>
#include <stdexcept>
#include <string_view>

#define CHECK(expr) do { if (!(expr)) { std::fprintf(stderr, "%s:%d: %s\n", __FILE__, __LINE__, #expr); return 1; } } while (0)

using coacd::vec3d;
using coacd::vec3i;

static bool same_node(const coacd::BVHNode &a, const coacd::BVHNode &b)
{
    return a.aabbMin == b.aabbMin && a.aabbMax == b.aabbMax &&
           a.left == b.left && a.right == b.right && a.firstTri == b.firstTri && a.numTri == b.numTri;
}

static int check_rows(std::span<const vec3d> points, const std::array<vec3i, 3> &input,
                      const coacd::BVHView &expected)
{
    auto triangles = input;
    std::array<coacd::BVHNode, 5> nodes;
    std::array<vec3d, 3> centroids;
    constexpr coacd::BVHNode untouched{{1, 2, 3}, {4, 5, 6}, -3, -4, -5, -6};
    constexpr vec3d untouched_centroid{7, 8, 9};
    nodes.fill(untouched);
    centroids.fill(untouched_centroid);
    CHECK(coacd::bvh_build({points, triangles, std::span(nodes).first(4), centroids}) == 0);
    CHECK(coacd::bvh_build({points, triangles, nodes, std::span(centroids).first(2)}) == 0);
    CHECK(coacd::bvh_build({points, {}, nodes, centroids}) == 0);
    CHECK(triangles == input);
    for (const auto &node : nodes) CHECK(same_node(node, untouched));
    for (const auto &centroid : centroids) CHECK(centroid == untouched_centroid);

    const int used = coacd::bvh_build({points, triangles, nodes, centroids});
    CHECK(used == 3 && size_t(used) == expected.nodes.size());
    const coacd::BVHView view{points, triangles, std::span(nodes).first(used)};
    CHECK(std::ranges::equal(view.triangles, expected.triangles));
    CHECK(std::ranges::equal(view.nodes, expected.nodes, same_node));
    for (const auto &node : std::span(nodes).subspan(used)) CHECK(same_node(node, untouched));
    centroids.fill(untouched_centroid);
    CHECK(coacd::bvh_intersect(view, input.front()) == TRIANGLE_SEPARATE);
    CHECK(coacd::bvh_intersect(view, {12, 9, 10}) == TRIANGLE_SEPARATE);
    CHECK(coacd::bvh_intersect(view, {9, 10, 11}) == TRIANGLE_INTERSECTS);
    return 0;
}

static int check_scratch(std::span<const vec3d> points, std::span<const vec3i> faces,
                         const coacd::BVHView &expected)
{
    alignas(vec3d) std::array<unsigned char, sizeof(vec3d) * 4> storage;
    const size_t required = alignof(vec3d) + faces.size() * sizeof(vec3d);
    scratch_arena scratch{storage.data(), required - 1, 0, 0};
    auto *prefix = static_cast<unsigned char *>(scratch_take(&scratch, 1, 1, 1));
    CHECK(prefix == storage.data());
    *prefix = 0xd3;
    try {
        coacd::BVH short_tree(points, faces, scratch);
        CHECK(false);
    } catch (const std::bad_alloc &) {
        CHECK(scratch.used == 1 && scratch.peak == 1 && *prefix == 0xd3);
    }

    scratch.capacity = required;
    for (int attempt = 0; attempt < 2; ++attempt) {
        coacd::BVH tree(points, faces, scratch);
        CHECK(scratch.used == 1 && scratch.peak == required && *prefix == 0xd3);
        const coacd::BVHView view = tree.view();
        CHECK(std::ranges::equal(view.triangles, expected.triangles));
        CHECK(std::ranges::equal(view.nodes, expected.nodes, same_node));
        // Reuse the rewound storage while the tree still answers queries.
        auto *reuse = static_cast<unsigned char *>(scratch_take(&scratch, required - 1, 1, 1));
        CHECK(reuse == storage.data() + 1);
        std::fill_n(reuse, required - 1, 0x55);
        CHECK(!tree.IntersectBVH(faces[0]));
        CHECK(tree.IntersectBVH({9, 10, 11}));
        CHECK(scratch_rewind(&scratch, 1) && *prefix == 0xd3);
    }
    return 0;
}

static int check_visit_order()
{
    constexpr std::array<vec3d, 9> points{{
        {0, 0, 0}, {1, 0, 0}, {2, 0, 0}, {.25, 0, 0}, {1.5, 0, 0}, {2.5, 0, 0},
        {0, -1, 0}, {3, -1, 0}, {1.5, 1, 0},
    }};
    constexpr std::array<vec3i, 2> triangles{{{0, 1, 2}, {6, 7, 8}}};
    std::array<coacd::BVHNode, 3> nodes{{
        {{0, -1, 0}, {3, 1, 0}, 1, 2, 0, 0},
        {{0, 0, 0}, {2, 0, 0}, 0, 0, 0, 1},
        {{0, -1, 0}, {3, 1, 0}, 0, 0, 1, 1},
    }};
    const coacd::BVHView view{points, triangles, nodes};
    CHECK(coacd::bvh_intersect(view, {3, 4, 5}) == TRIANGLE_NO_NORMALS);
    std::swap(nodes[0].left, nodes[0].right);
    CHECK(coacd::bvh_intersect(view, {3, 4, 5}) == TRIANGLE_INTERSECTS);
    return 0;
}

static int check_manifold()
{
    coacd::Model mesh;
    mesh.points = {{0, 0, 0}, {1, 0, 0}, {0, 1, 0}, {0, 0, 1}};
    const std::vector<vec3i> outward{{0, 2, 1}, {0, 1, 3}, {0, 3, 2}, {1, 2, 3}};
    const auto check = [&](bool expected, std::string_view diagnostic) {
        const auto points = mesh.points;
        std::ostringstream log;
        auto *previous = std::cout.rdbuf(log.rdbuf());
        bool actual;
        try {
            actual = coacd::IsManifold(mesh);
        } catch (...) {
            std::cout.rdbuf(previous);
            throw;
        }
        std::cout.rdbuf(previous);
        return actual == expected && mesh.points == points && log.str().find(diagnostic) != std::string::npos;
    };

    mesh.triangles = outward;
    CHECK(check(true, "Reversed: {},0") && mesh.triangles == outward);
    for (auto &tri : mesh.triangles) std::swap(tri[0], tri[1]);
    CHECK(check(true, "Reversed: {},1") && mesh.triangles == outward);

    // The first case is both open and duplicated. Diagnose the duplicate first.
    const std::vector<vec3i> duplicate{{0, 1, 2}, {1, 2, 3}};
    mesh.triangles = duplicate;
    CHECK(check(false, "Wrong triangle orientation") && mesh.triangles == duplicate);
    const std::vector<vec3i> open{{std::numeric_limits<int>::min(), 1, std::numeric_limits<int>::max()}};
    mesh.triangles = open;
    CHECK(check(false, "Unclosed mesh") && mesh.triangles == open);
    const std::vector<vec3i> self_edge{{0, 0, 1}};
    mesh.triangles = self_edge;
    CHECK(check(true, "Reversed: {},0") && mesh.triangles == self_edge);

    // Two individually closed, intersecting tetrahedra with disjoint point IDs.
    mesh.triangles = outward;
    for (size_t i = 0; i < 4; ++i) {
        auto p = mesh.points[i];
        for (double &axis : p) axis += .2;
        mesh.points.push_back(p);
    }
    for (auto tri : outward) {
        for (int &point : tri) point += 4;
        mesh.triangles.push_back(tri);
    }
    const auto crossing = mesh.triangles;
    CHECK(check(false, "Triangle self-intersection") && mesh.triangles == crossing);
    return 0;
}

int main()
{
    constexpr std::array<vec3d, 13> points{{
        {10, 0, 0}, {12, 0, 0}, {10, 2, 0},
        {0, 0, 0}, {2, 0, 0}, {0, 2, 0},
        {5, 0, 0}, {7, 0, 0}, {5, 2, 0},
        {0.5, 0.5, -1}, {0.5, 0.5, 1}, {0.5, 1.5, 0}, {0, 0, 0},
    }};
    std::array<vec3i, 3> faces{{{0, 1, 2}, {3, 4, 5}, {6, 7, 8}}};
    const auto original = faces;
    coacd::BVH tree(points, faces);
    const coacd::BVHView view = tree.view();
    const std::array expected{faces[2], faces[1], faces[0]};
    CHECK(view.points.data() == points.data() && view.points.size() == points.size());
    CHECK(view.triangles.data() != faces.data() && faces == original);
    CHECK(std::ranges::equal(view.triangles, expected));
    CHECK(view.nodes.size() == 3);
    const auto &root = view.nodes[0];
    CHECK(root.left == 1 && root.right == 2 && root.firstTri == 0 && root.numTri == 0);
    CHECK((root.aabbMin == vec3d{0, 0, 0} && root.aabbMax == vec3d{12, 2, 0}));
    CHECK(!tree.IntersectBVH(faces[0])); // Self/shared vertices are excluded.
    CHECK(!tree.IntersectBVH({12, 9, 10})); // Same point with a different ID is also excluded.
    CHECK(tree.IntersectBVH({9, 10, 11}));
    CHECK(check_rows(points, faces, view) == 0);
    CHECK(check_scratch(points, faces, view) == 0);

    // The first split axis fails but still permutes triangles before retrying.
    constexpr std::array<vec3d, 9> retry_points{{
        {0, 4, 0}, {9, 4, 0}, {9, 4.5, 0},
        {0, 0, 0}, {9, 0, 0}, {9, .5, 0},
        {0, 2, 0}, {9, 2, 0}, {9, 2.5, 0},
    }};
    const std::array<vec3i, 3> retry_faces{{{0, 1, 2}, {3, 4, 5}, {6, 7, 8}}};
    coacd::BVH retry_tree(retry_points, retry_faces);
    const coacd::BVHView retry_view = retry_tree.view();
    const std::array retry_expected{retry_faces[1], retry_faces[2], retry_faces[0]};
    CHECK(std::ranges::equal(retry_view.triangles, retry_expected));
    CHECK(retry_view.nodes[1].numTri == 2 && retry_view.nodes[2].numTri == 1);

    constexpr std::array<vec3d, 6> collinear{{
        {0, 0, 0}, {1, 0, 0}, {2, 0, 0}, {0.25, 0, 0}, {1.5, 0, 0}, {2.5, 0, 0},
    }};
    constexpr std::array<vec3i, 1> first_line{{{0, 1, 2}}};
    coacd::BVH line_tree(collinear, first_line);
    CHECK(coacd::bvh_intersect(line_tree.view(), {3, 4, 5}) == TRIANGLE_NO_NORMALS);
    try {
        line_tree.IntersectBVH({3, 4, 5});
        CHECK(false);
    } catch (const std::logic_error &error) {
        CHECK(std::string_view(error.what()) == "unexpected code path was hit");
    }
    try {
        coacd::BVH empty_tree({}, {});
        CHECK(false);
    } catch (const std::length_error &) {
        // Legacy owning adapter rejects an empty tree, unlike raw build status.
    }
    CHECK(check_visit_order() == 0);
    return check_manifold();
}
