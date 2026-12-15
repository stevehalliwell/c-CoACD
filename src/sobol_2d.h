#pragma once

#include <array>
#include <bit>
#include <cstdint>
#include <stdexcept>

namespace coacd
{
    namespace sobol_2d
    {
        // Same 30-bit direction numbers as the first two dimensions of i4_sobol.
        constexpr unsigned BitCount = 30;
        constexpr std::uint32_t Limit = (1u << BitCount) - 1;

        constexpr auto MakeSecondDirections()
        {
            std::array<std::uint32_t, BitCount> directions{};
            directions[0] = 1u << (BitCount - 1);
            for (unsigned i = 1; i < BitCount; ++i)
                directions[i] = directions[i - 1] ^ (directions[i - 1] >> 1);
            return directions;
        }

        inline constexpr auto SecondDirections = MakeSecondDirections();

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

        // Initial sample indices are 0–1000. Larger triangle sample counts
        // continue with the same sequence through the direct lookup.
        inline constexpr auto Prefix = [] {
            std::array<std::array<float, 2>, 1024> table{};
            for (std::uint32_t i = 0; i < table.size(); ++i)
                table[i] = At(i);
            return table;
        }();
    }

    inline void NextSobol2D(int &seed, float (&point)[2])
    {
        const auto index = static_cast<std::uint32_t>(seed < 0 ? 0 : seed);
        if (index >= sobol_2d::Limit)
            throw std::runtime_error("SEED too large");
        const auto sample = index < sobol_2d::Prefix.size() ? sobol_2d::Prefix[index] : sobol_2d::At(index);
        point[0] = sample[0];
        point[1] = sample[1];
        seed = static_cast<int>(index + 1);
    }
}
