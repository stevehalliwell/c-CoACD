#include "process.h"
#include "bvh.h"
#include "scratch_arena.h"

#include <algorithm>
#include <memory>
#include <new>
#include <stdexcept>
#include <type_traits>

namespace coacd
{
    MeshQualification QualifyMesh(Model &input)
    {
        logger::info(" - Manifold Check");
        clock_t start, end;
        start = clock();
        struct Edge
        {
            int from, to;
            bool operator==(const Edge &) const = default;

            auto endpoints() const { return std::minmax(from, to); }
            bool operator<(const Edge &other) const
            {
                const auto [low, high] = endpoints();
                const auto [otherLow, otherHigh] = other.endpoints();
                if (low != otherLow) return low < otherLow;
                if (high != otherHigh) return high < otherHigh;
                return from < other.from; // Forward first within a canonical pair.
            }
        };
        static_assert(std::is_trivial_v<Edge> && 3 * sizeof(Edge) == sizeof(vec3d));
        static_assert(alignof(Edge) <= alignof(vec3d));
        const size_t faceCount = input.triangles.size();
        if (faceCount > PTRDIFF_MAX / sizeof(vec3d))
            throw std::length_error("Too many edges for manifold check");
        const size_t bytes = faceCount * sizeof(vec3d);
        auto block = bytes ? std::make_unique_for_overwrite<unsigned char[]>(bytes) : nullptr;
        scratch_arena scratch{block.get(), bytes, 0, 0};

        // Sort scratch edges, not input geometry. Check duplicates before missing reverses.
        {
            const size_t edgeCount = 3 * faceCount;
            void *rows = scratch_take(&scratch, edgeCount, sizeof(Edge), alignof(Edge));
            if (edgeCount && !rows) throw std::bad_alloc{};
            std::span<Edge> edges{rows ? ::new (rows) Edge[edgeCount] : nullptr, edgeCount};
            size_t next = 0;
            for (const vec3i &tri : input.triangles)
                for (int j = 0; j < 3; ++j)
                    edges[next++] = {tri[j], tri[(j + 1) % 3]};
            std::sort(edges.begin(), edges.end());
            if (std::adjacent_find(edges.begin(), edges.end()) != edges.end())
            {
                logger::info("\tWrong triangle orientation");
                end = clock();
                logger::info("Manifold Check Time: {}s", double(end - start) / CLOCKS_PER_SEC);
                return MeshQualification::topology;
            }
            for (size_t i = 0; i < edges.size();)
            {
                const Edge &edge = edges[i++];
                if (edge.from == edge.to) // A self-edge is its own reverse.
                    continue;
                if (i == edges.size() || edges[i].endpoints() != edge.endpoints())
                {
                    logger::info("\tUnclosed mesh");
                    end = clock();
                    logger::info("Manifold Check Time: {}s", double(end - start) / CLOCKS_PER_SEC);
                    return MeshQualification::topology;
                }
                ++i;
            }
        }
        logger::info("[1/3] Edge check finish");

        // Reuse the edge block for centroids, then release it before traversal.
        scratch_rewind(&scratch, 0);
        BVH bvhTree(input.points, input.triangles, scratch);
        scratch = {};
        block.reset();
        for (int i = 0; i < (int)input.triangles.size(); i++)
        {
            bool is_intersect = bvhTree.IntersectBVH(input.triangles[i]);
            if (is_intersect)
            {
                logger::info("\tTriangle self-intersection");
                end = clock();
                logger::info("Manifold Check Time: {}s", double(end - start) / CLOCKS_PER_SEC);
                return MeshQualification::self_intersection;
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

        return MeshQualification::pass;
    }
}
