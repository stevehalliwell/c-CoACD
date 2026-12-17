#include "process.h"
#include "decimate_scratch.h"
#include "hull_workspace.h"

#include <algorithm>
#include <cassert>
#include <cmath>
#include <compare>
#include <limits>
#include <memory>
#include <span>
#include <vector>

namespace coacd
{
    using decimate_detail::EdgeCost;

    static double EdgeLength(const vec3d &a, const vec3d &b)
    {
        return sqrt(pow(a[0] - b[0], 2) + pow(a[1] - b[1], 2) + pow(a[2] - b[2], 2));
    }

    namespace decimate_detail
    {
        static bool operator<(const EdgeCost &a, const EdgeCost &b)
        {
            // Match the original pair comparison. An unordered cost does not reach the IDs.
            if (const auto order = a.cost <=> b.cost; order != 0) return order < 0;
            if (a.first != b.first) return a.first < b.first;
            return a.second < b.second;
        }
    }

    // The host sizes edges to the exact number of descending edges in faces.
    static void EmitEdges(std::span<const vec3i> faces, std::span<const vec3d> points,
                          std::span<EdgeCost> edges)
    {
        size_t count = 0;
        for (const auto &face : faces)
        {
            for (size_t j = 0; j < 3; ++j)
            {
                const int first = face[j], second = face[(j + 1) % 3];
                if (first <= second) continue;
                assert(count < edges.size());
                edges[count++] = {EdgeLength(points[first], points[second]), first, second};
            }
        }
        assert(count == edges.size());
    }

    static void RemapEdges(std::span<EdgeCost> edges, std::span<const vec3d> points,
                           int first, int second, int new_pt_idx)
    {
        assert(static_cast<size_t>(new_pt_idx) < points.size());
        for (auto &edge : edges)
        {
            if (edge.first == first && edge.second == second)
                edge.cost = INF;
            else if (edge.first == first || edge.first == second)
            {
                edge.cost = EdgeLength(points[new_pt_idx], points[edge.second]);
                edge.first = new_pt_idx;
            }
            else if (edge.second == first || edge.second == second)
            {
                edge.cost = EdgeLength(points[edge.first], points[new_pt_idx]);
                edge.second = edge.first;
                edge.first = new_pt_idx; // Larger endpoint first.
            }
        }
    }

    static size_t PackSurvivors(std::span<const vec3d> points, std::span<const unsigned char> removed,
                                std::span<vec3d> packed)
    {
        assert(points.size() <= removed.size() && points.size() <= packed.size());
        size_t count = 0;
        for (size_t i = 0; i < points.size(); ++i)
        {
            if (!removed[i]) packed[count++] = points[i];
        }
        return count;
    }

    struct DecimateSlab
    {
        std::unique_ptr<unsigned char[]> storage;
        size_t capacity = 0;

        scratch_arena borrow(size_t bytes)
        {
            if (capacity < bytes)
            {
                storage.reset(new unsigned char[bytes]);
                capacity = bytes;
            }
            return {storage.get(), capacity, 0, 0};
        }
    };

    static void DecimateWithScratch(Model &ch, int tgt_pts, const std::string &apx_mode, HullScratch &hull,
                                    DecimateSlab &reusable)
    {
        using namespace decimate_detail;
        constexpr int index_limit = std::numeric_limits<int>::max();
        const size_t point_count = ch.points.size();
        if (point_count > index_limit) throw std::bad_alloc{};
        if (tgt_pts >= static_cast<int>(point_count)) return;
        const int64_t collapses = static_cast<int64_t>(point_count) - tgt_pts;
        if (collapses > index_limit - static_cast<int64_t>(point_count)) throw std::bad_alloc{};
        const size_t point_ids = point_count + static_cast<size_t>(collapses);

        size_t edge_count = 0;
        for (const auto &face : ch.triangles)
            edge_count += (face[0] > face[1]) + (face[1] > face[2]) + (face[2] > face[0]);
        assert(edge_count > 0);

        constexpr size_t retained_limit = 64 * 1024;
        const size_t bytes = scratch_bytes(point_ids, edge_count);
        DecimateSlab spill;
        auto arena = (bytes <= retained_limit ? reusable : spill).borrow(bytes);
        const std::span<unsigned char> removed{take<unsigned char>(arena, point_ids), point_ids};
        std::fill(removed.begin(), removed.end(), 0);
        const size_t after_flags = arena.used;
        {
            const std::span<EdgeCost> edges{take<EdgeCost>(arena, edge_count), edge_count};
            EmitEdges(ch.triangles, ch.points, edges);

            for (int64_t step = 0; step < collapses; ++step)
            {
                std::sort(edges.data(), edges.data() + edges.size());
                const int first = edges[0].first, second = edges[0].second;
                const vec3d new_pt = {0.5 * (ch.points[first][0] + ch.points[second][0]),
                                      0.5 * (ch.points[first][1] + ch.points[second][1]),
                                      0.5 * (ch.points[first][2] + ch.points[second][2])};

                removed[first] = removed[second] = 1;
                ch.points.push_back(new_pt);
                edges[0].cost = INF;

                // Borrow points only after append, which may move the vector.
                const int new_pt_idx = static_cast<int>(ch.points.size() - 1);
                RemapEdges(edges, ch.points, first, second, new_pt_idx);
            }
        }
        scratch_rewind(&arena, after_flags);

        const std::span<vec3d> packed{take<vec3d>(arena, point_ids), point_ids};
        const size_t count = PackSurvivors(ch.points, removed, packed);
        ComputeApxPoints(packed.first(count), ch, apx_mode, hull);
    }

    void DecimateCH(Model &ch, int tgt_pts, const std::string &apx_mode, HullScratch &hull)
    {
        DecimateSlab scratch;
        DecimateWithScratch(ch, tgt_pts, apx_mode, hull, scratch);
    }

    void DecimateConvexHulls(vector<Model> &cvxs, Params &params, HullScratch &hull)
    {
        logger::info(" - Simplify Convex Hulls");
        DecimateSlab scratch;
        for (auto &cvx : cvxs)
            DecimateWithScratch(cvx, params.max_ch_vertex, params.apx_mode, hull, scratch);
    }
}
