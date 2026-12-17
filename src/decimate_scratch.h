#pragma once

#include "scratch_arena.h"

#include <algorithm>
#include <array>
#include <compare>
#include <cstddef>
#include <new>
#include <type_traits>

namespace coacd::decimate_detail
{
    struct EdgeCost
    {
        double cost;
        int first, second;

        // Keep the old pair order: length, larger endpoint, smaller endpoint.
        auto operator<=>(const EdgeCost &) const = default;
    };

    inline size_t scratch_bytes(size_t point_ids, size_t edges)
    {
        using Point = std::array<double, 3>;
        constexpr size_t padding = std::max(alignof(EdgeCost), alignof(Point)) - 1;
        constexpr size_t limit = PTRDIFF_MAX;
        // Removed flags live through compaction. Edges and packed points do not overlap in time.
        if (point_ids > (limit - padding) / (1 + sizeof(Point))) throw std::bad_alloc{};
        const size_t prefix = point_ids + padding;
        if (edges > (limit - prefix) / sizeof(EdgeCost)) throw std::bad_alloc{};
        return prefix + std::max(edges * sizeof(EdgeCost), point_ids * sizeof(Point));
    }

    template<class T> T *take(scratch_arena &arena, size_t count)
    {
        static_assert(std::is_trivial_v<T> && alignof(T) <= alignof(std::max_align_t));
        void *rows = scratch_take(&arena, count, sizeof(T), alignof(T));
        if (!rows) throw std::bad_alloc{};
        return ::new (rows) T[count];
    }
}
