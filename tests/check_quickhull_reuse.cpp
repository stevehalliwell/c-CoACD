#include "deps_buffers.h"
#include "hull_workspace.h"
#include "quickhull/QuickHull.hpp"

#include <algorithm>
#include <bit>
#include <cstdint>
#include <cstdio>
#include <random>

int main()
{
    using namespace coacd::deps_detail;
    coacd::QuickHullWorkspace workspace{};
    const auto handle = workspace.get_or_create();
    std::vector<std::array<double, 3>> source, points;
    std::vector<std::array<int, 3>> triangles;
    std::mt19937 rng(1235);
    std::uniform_int_distribution<int> coord(-40, 40);
    for (unsigned i = 0; i < 2000; ++i)
    {
        source.clear();
        std::vector<quickhull::Vector3<float>> source_float;
        const unsigned count = i < 6 ? i : rng() % 300;
        for (unsigned j = 0; j < count; ++j)
        {
            const float x = static_cast<float>(coord(rng));
            const float y = i % 5 == 0 ? 1 : static_cast<float>(coord(rng));
            const float z = i % 3 == 0 || i % 5 == 0 ? 0 : static_cast<float>(coord(rng));
            source.push_back({x, y, z});
            source_float.emplace_back(x, y, z);
        }
        quickhull::QuickHull<float> fresh;
        bool valid = false;
        const auto old = fresh.getConvexHull(source_float, true, false, valid);
        points.clear();
        triangles.clear();
        auto vertices = output(points);
        auto faces = output(triangles);
        if (workspace.get_or_create() != handle) return 1;
        const auto result = deps_quickhull(borrow(source), handle, &vertices, &faces);
        points.resize(vertices.size);
        triangles.resize(faces.size);
        const auto &indices = old.getIndexBuffer();
        bool same = result == (valid ? DEPS_OK : DEPS_NO_RESULT);
        if (same && valid)
        {
            same = triangles.size() * 3 == indices.size() && points.size() == old.getVertexBuffer().size();
            for (std::size_t t = 0; same && t < triangles.size(); ++t)
                for (std::size_t j = 0; same && j < 3; ++j)
                    same = std::size_t(triangles[t][j]) == indices[3 * t + (2 - j)]; // Core reverses winding.
            same = same && std::equal(points.begin(), points.end(), old.getVertexBuffer().begin(), [](const auto &a, const auto &b) {
                return std::bit_cast<std::uint64_t>(a[0]) == std::bit_cast<std::uint64_t>(double(b.x))
                    && std::bit_cast<std::uint64_t>(a[1]) == std::bit_cast<std::uint64_t>(double(b.y))
                    && std::bit_cast<std::uint64_t>(a[2]) == std::bit_cast<std::uint64_t>(double(b.z));
            });
        }
        if (!same)
        {
            std::fprintf(stderr, "Hull reuse changed case %u (%u input points)\n", i, count);
            return 1;
        }
    }
}
