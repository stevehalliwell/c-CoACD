#include "sobol_2d.h"

#include <bit>
#include <cstdio>
#include <random>

void i4_sobol(int dim_num, int *seed, float quasi[]);

static bool Check(int index)
{
    int old_seed = index, new_seed = index;
    float old_point[2], new_point[2];
    i4_sobol(2, &old_seed, old_point);
    coacd::NextSobol2D(new_seed, new_point);
    if (old_seed == new_seed &&
        std::bit_cast<std::uint32_t>(old_point[0]) == std::bit_cast<std::uint32_t>(new_point[0]) &&
        std::bit_cast<std::uint32_t>(old_point[1]) == std::bit_cast<std::uint32_t>(new_point[1]))
        return true;
    std::fprintf(stderr, "Sobol mismatch at index %d\n", index);
    return false;
}

int main()
{
    for (int i = -1; i < 100'000; ++i)
        if (!Check(i)) return 1;

    // Match triangle sampling order: random initial index, then sequential points.
    std::mt19937 rng(1235);
    for (int block = 0; block < 10'000; ++block)
    {
        int index = static_cast<int>(rng() % 1001);
        int count = static_cast<int>(rng() % 1000);
        for (int i = 0; i < count; ++i)
            if (!Check(index + i)) return 1;
    }

    // Known direction numbers for the highest bit and the original end of range.
    const auto high = coacd::sobol_2d::At(1u << 29);
    if (high[0] != 0x1.8p-29f || high[1] != 0x1.111112p-2f) return 1;
    int index = (1 << 30) - 2;
    float point[2];
    coacd::NextSobol2D(index, point);
    try
    {
        coacd::NextSobol2D(index, point);
        return 1;
    }
    catch (const std::runtime_error &)
    {
        return 0;
    }
}
