// Clean pair-gate timing. Usage: score-gate-replay CAPTURE_SUBSET.bin ...
// Each input is a bounded group of gate_capture records. TSV reports one row
// per argument. Loading, warming, and checking exact distance bits are untimed.
#include "src/deps.h"
#include <algorithm>
#include <array>
#include <bit>
#include <chrono>
#include <cstdint>
#include <cstdio>
#include <vector>

namespace {
using Point = std::array<double, 3>;
static_assert(sizeof(Point) == 3 * sizeof(double) && sizeof(double) == 8);
struct Pair {
    std::vector<Point> a, b;
    double expected;
};

bool load(std::FILE *input, std::vector<Pair> &pairs)
{
    for (;;) {
        uint64_t counts[2];
        const auto bytes = std::fread(counts, 1, sizeof(counts), input);
        if (!bytes && std::feof(input)) return !pairs.empty();
        if (bytes != sizeof(counts) || pairs.size() == 64 || counts[0] > 16384 || counts[1] > 16384) return false;
        auto &pair = pairs.emplace_back();
        if (std::fread(&pair.expected, sizeof(double), 1, input) != 1) return false;
        pair.a.resize(static_cast<size_t>(counts[0]));
        pair.b.resize(static_cast<size_t>(counts[1]));
        if ((!pair.a.empty() && std::fread(pair.a.data(), sizeof(Point), pair.a.size(), input) != pair.a.size()) ||
            (!pair.b.empty() && std::fread(pair.b.data(), sizeof(Point), pair.b.size(), input) != pair.b.size())) return false;
    }
}

bool time_group(const std::vector<Pair> &pairs, int index)
{
    using Clock = std::chrono::steady_clock;
    using Ns = std::chrono::duration<double, std::nano>;
    const auto measure = [&](int loops, bool validate) {
        const auto start = Clock::now();
        for (int i = 0; i < loops; ++i) {
            for (const auto &pair : pairs) {
                double distance;
                if (deps_min_point_distance({pair.a.data(), pair.a.size(), sizeof(Point)},
                                            {pair.b.data(), pair.b.size(), sizeof(Point)}, &distance) != DEPS_OK ||
                    (validate && std::bit_cast<uint64_t>(distance) != std::bit_cast<uint64_t>(pair.expected))) return -1.0;
            }
        }
        return Ns(Clock::now() - start).count();
    };
    if (measure(2, true) < 0) return false;
    int loops = 1;
    while (loops < 131072) {
        const double elapsed = measure(loops, false);
        if (elapsed < 0) return false;
        if (elapsed >= 8e6) break;
        loops *= 2;
    }
    double batches[7];
    for (auto &batch : batches) {
        const double elapsed = measure(loops, false);
        if (elapsed < 0) return false;
        batch = elapsed / (static_cast<double>(loops) * pairs.size());
    }
    if (measure(1, true) < 0) return false;
    std::sort(std::begin(batches), std::end(batches));
    std::printf("%d\t%zu\t%d\t%.3f\t%.3f\t%.3f\n", index, pairs.size(), loops, batches[3], batches[0], batches[6]);
    return true;
}
}

int main(int argc, char **argv)
{
    if (argc < 2) {
        std::fputs("Usage: score-gate-replay CAPTURE_SUBSET.bin ...\n", stderr);
        return 2;
    }
    std::puts("group\tpairs\tloops\tmedian_ns\tmin_ns\tmax_ns");
    for (int i = 1; i < argc; ++i) {
        std::FILE *input = std::fopen(argv[i], "rb");
        std::vector<Pair> pairs;
        const bool loaded = input && load(input, pairs);
        if (input) std::fclose(input);
        const bool valid = loaded && time_group(pairs, i);
        if (!valid) {
            std::fprintf(stderr, "Invalid replay input, allocation, or score mismatch: %s\n", argv[i]);
            return 1;
        }
    }
    return std::fflush(stdout) != 0;
}
