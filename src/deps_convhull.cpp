#include "deps_hull_output.h"

#include <convhull_3d.h>

#include <algorithm>
#include <climits>
#include <cstdlib>
#include <memory>

namespace
{
    using namespace coacd::deps_detail;

    HullPoint point(const ch_vertex &v) { return {v.v[0], v.v[1], v.v[2]}; }

    bool move_seed_vertex(std::vector<ch_vertex> &vertices, size_t index, auto measure)
    {
        auto begin = vertices.begin() + index;
        auto best = begin;
        double best_measure = 0;
        for (auto it = begin; it != vertices.end(); ++it)
        {
            const double score = measure(point(*it));
            if (score > best_measure)
            {
                best_measure = score;
                best = it;
            }
        }
        if (best_measure == 0) return false;
        std::iter_swap(begin, best);
        return true;
    }
}

extern "C" deps_status deps_convhull_hull(deps_rows xyz, deps_output *points, deps_output *triangles)
{
    using namespace coacd::deps_detail;
    return status([&] {
        if (xyz.count < 4) return DEPS_NO_RESULT;
        if (xyz.count > INT_MAX / 4) return DEPS_ERROR; // Vendor indexing uses i * 4 + j.

        std::vector<ch_vertex> packed(xyz.count);
        for (size_t i = 0; i < xyz.count; ++i)
        {
            const auto p = read<double, 3>(xyz, i);
            // Match the bounds used by the vendor's span calculation.
            if (!finite(p) || std::abs(p[0]) >= 2.23e13 || std::abs(p[1]) >= 2.23e13 || std::abs(p[2]) >= 2.23e13)
                return DEPS_NO_RESULT;
            std::copy(p.begin(), p.end(), packed[i].v);
        }

        // Upstream takes the first four vertices as its simplex. Choose a
        // full-dimensional seed on the unperturbed inputs instead.
        const auto a = point(packed[0]);
        if (!move_seed_vertex(packed, 1, [&](HullPoint p) {
                const auto d = difference(p, a);
                return dot(d, d);
            })) return DEPS_NO_RESULT;
        const auto b = point(packed[1]);
        if (!move_seed_vertex(packed, 2, [&](HullPoint p) {
                const auto n = triangle_normal(a, b, p);
                return dot(n, n);
            })) return DEPS_NO_RESULT;
        const auto c = point(packed[2]);
        const auto normal = triangle_normal(a, b, c);
        if (!move_seed_vertex(packed, 3, [&](HullPoint p) { return std::abs(dot(normal, difference(p, a))); }))
            return DEPS_NO_RESULT;
        const auto d = point(packed[3]);
        const HullPoint interior{(a[0] + b[0] + c[0] + d[0]) / 4, (a[1] + b[1] + c[1] + d[1]) / 4,
                                 (a[2] + b[2] + c[2] + d[2]) / 4};

        int *raw = nullptr;
        int face_count = 0;
        convhull_3d_build(packed.data(), static_cast<int>(packed.size()), &raw, &face_count);
        const std::unique_ptr<int, decltype(&std::free)> faces(raw, std::free);
        if (!faces || face_count < 4) return DEPS_NO_RESULT;

        IndexedHullOutput output{std::vector<int>(xyz.count, -1), *points, *triangles};
        for (int face = 0; face < face_count; ++face)
        {
            HullFace ids{raw[3 * face], raw[3 * face + 1], raw[3 * face + 2]};
            std::array<HullPoint, 3> positions;
            for (int i = 0; i < 3; ++i)
            {
                if (ids[i] < 0 || static_cast<size_t>(ids[i]) >= xyz.count) return DEPS_ERROR;
                positions[i] = point(packed[ids[i]]);
            }
            const double side = dot(triangle_normal(positions[0], positions[1], positions[2]),
                                    difference(interior, positions[0]));
            if (!std::isfinite(side) || side == 0) return DEPS_NO_RESULT;
            if (side > 0)
            {
                std::swap(ids[1], ids[2]);
                std::swap(positions[1], positions[2]);
            }
            output.append_face(ids, positions);
        }
        return DEPS_OK;
    });
}
