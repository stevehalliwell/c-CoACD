#pragma once
#include "deps_buffers.h"
#include <cfloat>
#include <cmath>

namespace coacd::score_detail
{
    static inline double squared_distance(const double *a, const double *b)
    {
        double result = 0;
        for (int axis = 0; axis < 3; ++axis) {
            const double delta = a[axis] - b[axis];
            result += delta * delta;
        }
        return result;
    }

    static inline double linear_gate(deps_rows a, deps_rows b)
    {
        if (!a.count) return DBL_MAX;
        double best = DBL_MAX;
        for (size_t i = 0; i < a.count; ++i) {
            const auto *query = deps_detail::row<double>(a, i);
            for (size_t j = 0; j < b.count; ++j) {
                const double candidate = squared_distance(query, deps_detail::row<double>(b, j));
                if (candidate < best) best = candidate;
            }
            if (best == 0) break;
        }
        return std::sqrt(best);
    }
}
