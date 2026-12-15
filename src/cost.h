#pragma once
#include <iostream>
#include <string>
#include <fstream>
#include <vector>
#include <bit>
#include <cstddef>
#include <memory>
#include <memory_resource>

#include <math.h>
#include <limits>
#include <typeinfo>
#include <algorithm>
#include <assert.h>

#include "model_obj.h"

namespace coacd
{
    // One per scoring worker. No scores, cache entries, or output meshes alias this backing.
    struct ScoreScratch
    {
        struct Surface
        {
            vector<vec3d> points;
            vector<int> faces;
            PointCloud<double> cloud;
        };
        Surface first, second;
        struct IndexBacking
        {
            std::unique_ptr<std::byte[]> buffer;
            std::size_t capacity = 0;
            std::size_t needed = 0;

            std::pmr::monotonic_buffer_resource begin()
            {
                // Grow only between queries. The arena owns overflow until both trees are gone.
                const auto target = std::max<std::size_t>(64 * 1024, needed);
                if (target > capacity)
                {
                    constexpr auto max_power = std::size_t(1) << (std::numeric_limits<std::size_t>::digits - 1);
                    const auto next = target <= max_power ? std::bit_ceil(target) : target;
                    buffer = std::make_unique_for_overwrite<std::byte[]>(next);
                    capacity = next;
                }
                return std::pmr::monotonic_buffer_resource(buffer.get(), capacity, std::pmr::new_delete_resource());
            }

            void record(std::size_t bytes) { needed = std::max(needed, bytes); }
        } indices;
    };

    double ComputeRv(Model &tmesh1, Model &tmesh2, double k, double epsilon = 0.0001);
    double ComputeRv(Model &cvx1, Model &cvx2, Model &cvxCH, double k, double epsilon = 0.0001);
    double ComputeHb(Model &cvx1, Model &cvx2, Model &cvxCH, unsigned int resolution, unsigned int seed);
    double ComputeHCost(Model &tmesh1, Model &tmesh2, ScoreScratch &scratch, double k, unsigned int resolution, unsigned int seed = 1235, double epsilon = 0.0001, bool flag = false);
    double ComputeHCost(Model &cvx1, Model &cvx2, Model &cvxCH, double k, unsigned int resolution, unsigned int seed = 1235, double epsilon = 0.0001);
    double MeshDist(const Model &ch1, const Model &ch2, ScoreScratch &scratch);
}
