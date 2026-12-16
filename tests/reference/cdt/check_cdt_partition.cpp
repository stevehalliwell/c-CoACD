#include "deps.h"
#include "CDTUtils.h"
#include "portable_nth_element.hpp"

#include <algorithm>
#include <array>
#include <cstdio>
#include <numeric>

extern "C" void partition_c99(unsigned *, size_t, size_t, const deps_xy *, int);

namespace {
constexpr size_t max_points = 2048;
using Points = std::array<deps_xy, max_points>;
using Ids = std::array<unsigned, max_points + 2>;

bool compare(const Points &points, const Ids &ids, size_t count, size_t nth, int y_axis)
{
    auto expected = ids, actual = ids;
    const auto less = [&](unsigned a, unsigned b) {
        return y_axis ? points[a].y < points[b].y : points[a].x < points[b].x;
    };
    CDT::detail::portable_nth_element(expected.data() + 1, expected.data() + 1 + nth,
                                      expected.data() + 1 + count, less);
    partition_c99(actual.data() + 1, count, nth, points.data(), y_axis);
    if (std::equal(expected.begin(), expected.begin() + count + 2, actual.begin())) return true;
    std::fprintf(stderr, "Partition ID mismatch: count=%zu nth=%zu axis=%d\n", count, nth, y_axis);
    return false;
}

unsigned random_step(unsigned &state)
{
    state ^= state << 13;
    state ^= state >> 17;
    state ^= state << 5;
    return state;
}
}

int main()
{
    Points points{};
    Ids ids{};
    unsigned state = 0x56b58c8du;
    size_t cases = 0;
    size_t pattern_count = 1;
    // Exhaust all three-value coordinate patterns through length 9, including
    // both sides of the small-range cutoff and every allowed nth position.
    for (size_t count = 0; count <= 9; ++count, pattern_count *= 3) {
        ids[0] = ids[count + 1] = ~0u;
        std::iota(ids.begin() + 1, ids.begin() + 1 + count, 0u);
        for (size_t pattern = 0; pattern < pattern_count; ++pattern) {
            size_t code = pattern;
            for (size_t i = 0; i < count; ++i, code /= 3) {
                const double value = int(code % 3) - 1;
                points[i] = {value, -value};
            }
            for (size_t nth = 0; nth <= count; ++nth, ++cases)
                if (!compare(points, ids, count, nth, int((pattern + nth) & 1))) return 1;
        }
    }
    for (unsigned trial = 0; trial < 4096; ++trial, ++cases) {
        const size_t count = 1 + random_step(state) % max_points;
        const unsigned mode = trial % 8;
        ids[0] = ids[count + 1] = ~0u;
        std::iota(ids.begin() + 1, ids.begin() + 1 + count, 0u);
        for (size_t i = 0; i < count; ++i) {
            const auto draw = random_step(state);
            const double x = mode == 0 ? 0 : mode == 1 ? double(i) : mode == 2 ? double(count - i) :
                             mode == 3 ? double(i / 8) : double(draw % (mode == 4 ? 2 : mode == 5 ? 9 : 8191));
            points[i] = {x, -x};
        }
        if (mode >= 4)
            for (size_t i = count; i > 1; --i)
                std::swap(ids[i], ids[1 + random_step(state) % i]);
        const size_t nth = trial % 3 == 0 ? count / 2 : random_step(state) % count;
        if (!compare(points, ids, count, nth, int((trial / 8) & 1))) return 1;
    }
    std::printf("CDT partition: %zu complete ID permutations match\n", cases);
}
