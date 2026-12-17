#pragma once

#include <cassert>
#include <cmath>
#include <cstddef>
#include <cstdint>
#include <limits>
#include <span>

namespace coacd::merge_detail
{
    inline bool packed_count(std::size_t hulls, std::size_t capacity, std::int32_t &out) noexcept
    {
        constexpr auto index_limit = (std::numeric_limits<std::int32_t>::max)();
        if (hulls > static_cast<std::size_t>(index_limit)) return false;
        const auto n = static_cast<std::uint64_t>(hulls);
        const auto count = n < 2 ? 0 : n * (n - 1) / 2;
        if (count > index_limit || count > capacity) return false;
        out = static_cast<std::int32_t>(count);
        return true;
    }

    struct PackedPair
    {
        std::size_t row, column;
    };

    // Index is nonnegative and comes from a checked packed matrix. The
    // discriminant is below 2^34, so conversion to double is exact.
    inline PackedPair decode_pair(std::int32_t index) noexcept
    {
        assert(index >= 0);
        const auto offset = static_cast<std::uint64_t>(index);
        const auto root = static_cast<std::uint64_t>(std::sqrt(static_cast<double>(8 * offset + 1)));
        const auto row = (root + 1) / 2;
        const auto start = row * (row - 1) / 2;
        assert(start <= offset && offset - start < row);
        return {static_cast<std::size_t>(row), static_cast<std::size_t>(offset - start)};
    }

    struct MinimumCost
    {
        std::int32_t index;
        double cost;
    };

    // Strict comparison keeps the first tie and leaves the max-value sentinel unselected.
    inline MinimumCost find_minimum(std::span<const double> costs) noexcept
    {
        assert(costs.size() <= static_cast<std::size_t>((std::numeric_limits<std::int32_t>::max)()));
        MinimumCost best{-1, (std::numeric_limits<double>::max)()};
        const auto count = static_cast<std::int32_t>(costs.size());
        for (std::int32_t i = 0; i < count; ++i)
        {
            const double cost = costs[i];
            if (cost < best.cost) best = {i, cost};
        }
        return best;
    }

    // Lower triangle, row-major without diagonal. Before swap-back the last
    // hull is at index remaining. The host has already refreshed costs to merged.
    // Move the last hull's other costs into removed and return the kept prefix size.
    inline std::size_t compact_swap_back(std::span<double> costs, std::size_t remaining,
                                         std::size_t removed, std::size_t merged) noexcept
    {
        assert(merged < removed && removed <= remaining);
        assert(remaining <= costs.size());
        const std::size_t keep = costs.size() - remaining;
        assert(keep == (remaining * (remaining - 1)) / 2);
        if (removed == remaining) return keep;

        std::size_t destination = (removed * (removed - 1)) / 2;
        std::size_t source = keep;
        for (std::size_t i = 0; i < removed; ++i)
        {
            if (i != merged) costs[destination] = costs[source];
            ++destination;
            ++source;
        }

        ++source; // Skip the old cost between removed and the last hull.
        destination += removed;
        for (std::size_t i = removed + 1; i < remaining; ++i)
        {
            costs[destination] = costs[source++];
            destination += i;
        }
        return keep;
    }
}
