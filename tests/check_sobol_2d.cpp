#include "deps.h"

#include <bit>
#include <cstdint>
#include <cstdio>
#include <random>

void i4_sobol(int dim_num, int *seed, float quasi[]);

static bool Check(int index)
{
    int old_seed = index, new_seed = index;
    float old_point[2], new_point[2];
    i4_sobol(2, &old_seed, old_point);
    if (deps_sobol_next(&new_seed, new_point) == DEPS_OK && old_seed == new_seed &&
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
    float point[2];
    int index = 1 << 29;
    if (deps_sobol_next(&index, point) != DEPS_OK || index != (1 << 29) + 1 ||
        point[0] != 0x1.8p-29f || point[1] != 0x1.111112p-2f) return 1;
    index = (1 << 30) - 2;
    if (deps_sobol_next(&index, point) != DEPS_OK || index != (1 << 30) - 1) return 1;
    const float x = point[0], y = point[1];
    return deps_sobol_next(&index, point) == DEPS_ERROR && index == (1 << 30) - 1 &&
           point[0] == x && point[1] == y ? 0 : 1;
}
