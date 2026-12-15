#include "deps.h"

#include <array>
#include <bit>
#include <cstdint>
#include <iterator>

namespace
{
    // Same 30-bit direction numbers as the first two dimensions of i4_sobol.
    constexpr unsigned BitCount = 30;
    constexpr std::uint32_t Limit = (1u << BitCount) - 1;

    constexpr auto SecondDirections = [] {
        std::array<std::uint32_t, BitCount> directions{};
        directions[0] = 1u << (BitCount - 1);
        for (unsigned i = 1; i < BitCount; ++i)
            directions[i] = directions[i - 1] ^ (directions[i - 1] >> 1);
        return directions;
    }();

    constexpr std::array<float, 2> At(std::uint32_t index)
    {
        std::uint32_t gray = index ^ (index >> 1);
        std::uint32_t x = 0, y = 0;
        while (gray)
        {
            const unsigned bit = std::countr_zero(gray);
            x ^= 1u << (BitCount - 1 - bit);
            y ^= SecondDirections[bit];
            gray &= gray - 1;
        }
        constexpr float scale = 0x1p-30f;
        return {static_cast<float>(x) * scale, static_cast<float>(y) * scale};
    }

    constexpr deps_sobol_table MakePrefix()
    {
        deps_sobol_table table{};
        for (std::uint32_t i = 0; i < std::size(table.points); ++i)
        {
            const auto point = At(i);
            table.points[i][0] = point[0];
            table.points[i][1] = point[1];
        }
        return table;
    }
}

extern "C" constinit const deps_sobol_table deps_sobol_prefix = MakePrefix();

extern "C" deps_status deps_sobol_tail(unsigned index, float point[2])
{
    if (index >= Limit) return DEPS_ERROR;
    const auto sample = At(index);
    point[0] = sample[0];
    point[1] = sample[1];
    return DEPS_OK;
}
