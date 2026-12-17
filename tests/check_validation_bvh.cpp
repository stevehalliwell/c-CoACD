#include "bvh.h"

#include <algorithm>
#include <array>
#include <cstdio>
#include <stdexcept>
#include <string_view>

#define CHECK(expr) do { if (!(expr)) { std::fprintf(stderr, "%s:%d: %s\n", __FILE__, __LINE__, #expr); return 1; } } while (0)

int main()
{
    constexpr std::array<coacd::vec3d, 12> points{{
        {10, 0, 0}, {12, 0, 0}, {10, 2, 0},
        {0, 0, 0}, {2, 0, 0}, {0, 2, 0},
        {5, 0, 0}, {7, 0, 0}, {5, 2, 0},
        {0.5, 0.5, -1}, {0.5, 0.5, 1}, {0.5, 1.5, 0},
    }};
    std::array<coacd::vec3i, 3> faces{{{0, 1, 2}, {3, 4, 5}, {6, 7, 8}}};
    const auto original = faces;
    coacd::BVH tree(points, faces);
    CHECK(tree.points.data() == points.data() && tree.points.size() == points.size());
    CHECK(tree.triangles.data() != faces.data() && faces == original);
    CHECK(std::is_permutation(tree.triangles.begin(), tree.triangles.end(), faces.begin(), faces.end()));
    CHECK(!std::equal(tree.triangles.begin(), tree.triangles.end(), faces.begin()));
    CHECK(tree.nodesUsed > 1);
    CHECK(!tree.IntersectBVH(faces[0])); // Self/shared vertices are excluded.
    CHECK(tree.IntersectBVH({9, 10, 11}));

    constexpr std::array<coacd::vec3d, 6> collinear{{
        {0, 0, 0}, {1, 0, 0}, {2, 0, 0}, {0.25, 0, 0}, {1.5, 0, 0}, {2.5, 0, 0},
    }};
    constexpr std::array<coacd::vec3i, 1> first_line{{{0, 1, 2}}};
    coacd::BVH line_tree(collinear, first_line);
    try {
        line_tree.IntersectBVH({3, 4, 5});
        CHECK(false);
    } catch (const std::logic_error &error) {
        CHECK(std::string_view(error.what()) == "unexpected code path was hit");
    }
    return 0;
}
