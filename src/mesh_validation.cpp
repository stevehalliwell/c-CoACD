#include "process.h"
#include "bvh.h"

#include <algorithm>
#include <compare>
#include <stdexcept>
#include <vector>

namespace coacd
{
    bool IsManifold(Model &input)
    {
        logger::info(" - Manifold Check");
        clock_t start, end;
        start = clock();
        // Sort scratch edges, not input geometry. Check duplicates before missing reverses.
        {
            struct Edge
            {
                int low, high;
                bool reversed;
                auto operator<=>(const Edge &) const = default;
            };
            vector<Edge> edges;
            if (input.triangles.size() > edges.max_size() / 3)
                throw std::length_error("Too many edges for manifold check");
            edges.reserve(3 * input.triangles.size());
            for (const vec3i &tri : input.triangles)
            {
                for (int j = 0; j < 3; ++j)
                {
                    const int from = tri[j], to = tri[(j + 1) % 3];
                    edges.push_back({min(from, to), max(from, to), from > to});
                }
            }
            std::sort(edges.begin(), edges.end());
            if (std::adjacent_find(edges.begin(), edges.end()) != edges.end())
            {
                logger::info("\tWrong triangle orientation");
                end = clock();
                logger::info("Manifold Check Time: {}s", double(end - start) / CLOCKS_PER_SEC);
                return false;
            }
            for (size_t i = 0; i < edges.size();)
            {
                const Edge &edge = edges[i++];
                if (edge.low == edge.high) // A self-edge is its own reverse.
                    continue;
                if (i == edges.size() || edges[i].low != edge.low || edges[i].high != edge.high)
                {
                    logger::info("\tUnclosed mesh");
                    end = clock();
                    logger::info("Manifold Check Time: {}s", double(end - start) / CLOCKS_PER_SEC);
                    return false;
                }
                ++i;
            }
        }
        logger::info("[1/3] Edge check finish");

        // Check self-intersection
        BVH bvhTree(input.points, input.triangles);
        for (int i = 0; i < (int)input.triangles.size(); i++)
        {
            bool is_intersect = bvhTree.IntersectBVH(input.triangles[i]);
            if (is_intersect)
            {
                logger::info("\tTriangle self-intersection");
                end = clock();
                logger::info("Manifold Check Time: {}s", double(end - start) / CLOCKS_PER_SEC);
                return false;
            }
        }
        logger::info("[2/3] Self-intersection check finish");

        // Check triange orientation
        double mesh_vol = MeshVolume(input);
        if (mesh_vol < 0)
        {
            // Reverse all the triangles
            for (int i = 0; i < (int)input.triangles.size(); i++)
                std::swap(input.triangles[i][0], input.triangles[i][1]);
        }
        end = clock();

        logger::info("[3/3] Triangle orientation check finish. Reversed: {}", mesh_vol < 0);
        logger::info("Manifold Check Time: {}s", double(end - start) / CLOCKS_PER_SEC);

        return true;
    }
}
