#pragma once

#include <cassert>
#include <cstddef>
#include <cstdint>
#include <limits>
#include <span>

namespace coacd::merge_detail
{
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
