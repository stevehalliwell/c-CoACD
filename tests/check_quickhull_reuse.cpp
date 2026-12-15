#include "hull_workspace.h"

#include <algorithm>
#include <bit>
#include <cstdint>
#include <cstdio>
#include <random>

int main()
{
    coacd::QuickHullWorkspace workspace{};
    std::mt19937 rng(1235);
    std::uniform_int_distribution<int> coord(-40, 40);
    for (unsigned i = 0; i < 2000; ++i)
    {
        workspace.points.clear();
        const unsigned count = i < 6 ? i : rng() % 300;
        for (unsigned j = 0; j < count; ++j)
        {
            const float x = static_cast<float>(coord(rng));
            const float y = i % 5 == 0 ? 1 : static_cast<float>(coord(rng));
            const float z = i % 3 == 0 || i % 5 == 0 ? 0 : static_cast<float>(coord(rng));
            workspace.points.emplace_back(x, y, z);
        }
        quickhull::QuickHull<float> fresh;
        bool valid = false;
        const auto old = fresh.getConvexHull(workspace.points, true, false, valid);
        workspace.remap.assign(count, 0);
        std::vector<quickhull::Vector3<float>> points;
        std::vector<std::size_t> indices;
        const bool reused = workspace.hull.emitHullFaces(workspace.points, workspace.face_seen,
                                                        workspace.face_stack, [&](auto face) {
            for (auto &index : face)
            {
                if (!workspace.remap[index])
                {
                    points.push_back(workspace.points[index]);
                    workspace.remap[index] = points.size();
                }
                index = workspace.remap[index] - 1;
            }
            indices.insert(indices.end(), {face[0], face[2], face[1]});
        });
        if (valid != reused || (valid && (indices != old.getIndexBuffer() ||
            points.size() != old.getVertexBuffer().size() ||
            !std::equal(points.begin(), points.end(), old.getVertexBuffer().begin(), [](const auto &a, const auto &b) {
                return std::bit_cast<std::uint32_t>(a.x) == std::bit_cast<std::uint32_t>(b.x)
                    && std::bit_cast<std::uint32_t>(a.y) == std::bit_cast<std::uint32_t>(b.y)
                    && std::bit_cast<std::uint32_t>(a.z) == std::bit_cast<std::uint32_t>(b.z);
            }))))
        {
            std::fprintf(stderr, "Hull reuse changed case %u (%u input points)\n", i, count);
            return 1;
        }
    }
}
