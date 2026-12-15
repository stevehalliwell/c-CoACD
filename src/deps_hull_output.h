#pragma once

#include "deps_buffers.h"

#include <cmath>
#include <vector>

namespace coacd::deps_detail
{
    using HullPoint = std::array<double, 3>;
    using HullFace = std::array<int, 3>;

    inline HullPoint difference(HullPoint a, HullPoint b)
    {
        return {a[0] - b[0], a[1] - b[1], a[2] - b[2]};
    }

    inline double dot(HullPoint a, HullPoint b)
    {
        return a[0] * b[0] + a[1] * b[1] + a[2] * b[2];
    }

    inline HullPoint triangle_normal(HullPoint a, HullPoint b, HullPoint c)
    {
        const auto u = difference(b, a);
        const auto v = difference(c, a);
        return {u[1] * v[2] - u[2] * v[1], u[2] * v[0] - u[0] * v[2], u[0] * v[1] - u[1] * v[0]};
    }

    inline bool finite(HullPoint p)
    {
        return std::isfinite(p[0]) && std::isfinite(p[1]) && std::isfinite(p[2]);
    }

    // Compact input-indexed facets to this hull's local indices in face order.
    struct IndexedHullOutput {
        std::vector<int> local_ids;
        deps_output &points;
        deps_output &faces;
        int next_id = 0;

        void append_face(HullFace ids, const std::array<HullPoint, 3> &positions)
        {
            for (size_t i = 0; i < ids.size(); ++i)
            {
                int &local = local_ids[ids[i]];
                if (local == -1)
                {
                    append(points, positions[i]);
                    local = next_id++;
                }
                ids[i] = local;
            }
            append(faces, ids);
        }
    };
}
