// Exercise a reused score workspace across different sizes and skipped face queries.
#include "process.h"

#include <bit>
#include <cstdint>
#include <cstdio>

using namespace coacd;

static Model MeshWithTetrahedra(int count, double shift, double scale)
{
    Model mesh{};
    for (int i = 0; i < count; ++i)
    {
        const double x = shift + scale * i / 2;
        const int v = static_cast<int>(mesh.points.size());
        mesh.points.insert(mesh.points.end(), {{x, 0, 0}, {x + scale, 0, 0}, {x, scale, 0}, {x, 0, scale}});
        mesh.triangles.insert(mesh.triangles.end(), {{v, v + 2, v + 1}, {v, v + 1, v + 3},
                                                      {v, v + 3, v + 2}, {v + 1, v + 2, v + 3}});
    }
    return mesh;
}

static bool Exact(double a, double b)
{
    return std::bit_cast<std::uint64_t>(a) == std::bit_cast<std::uint64_t>(b);
}

int main()
{
    ScoreScratch reuse{};
    for (unsigned i = 0; i < 40; ++i)
    {
        auto a = MeshWithTetrahedra(i % 5 == 0 ? 0 : (i % 3 == 0 ? 16 : 1), i * 0.03125, 0.5);
        auto b = MeshWithTetrahedra(i % 7 == 0 ? 0 : (i % 3 == 1 ? 12 : 2), i * 0.0625, 0.625);
        ScoreScratch fresh{};
        const unsigned resolution = i % 13 == 0 ? 0 : 900 + i * 19;
        random_engine.seed(i);
        const double reference = ComputeHCost(a, b, fresh, 0.3, resolution, i);
        const auto end_state = random_engine;
        random_engine.seed(i);
        const double candidate = ComputeHCost(a, b, reuse, 0.3, resolution, i);
        if (!Exact(candidate, reference) || random_engine != end_state)
        {
            std::fprintf(stderr, "score or RNG mismatch at case %u\n", i);
            return 1;
        }
        if (!a.points.empty() && !b.points.empty())
        {
            const double reference_dist = MeshDist(a, b, fresh.second.cloud);
            const double candidate_dist = MeshDist(a, b, reuse.second.cloud);
            if (!Exact(candidate_dist, reference_dist)) return 2;
        }
    }
    std::puts("40 reused score workspace cases exact");
}
