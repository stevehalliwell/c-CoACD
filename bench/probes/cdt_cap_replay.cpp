// Verify exact cap status and ordered rows against pinned CDT and a local
// capture. No timing: validation also exercises short-span failure and retry.
#include "cdt_cap_capture.h"
#include "deps_buffers.h"

#include <algorithm>
#include <array>
#include <cmath>
#include <memory>
#include <random>
#include <type_traits>
#include <utility>
#include <vector>

deps_status cdt_flip_arena_cap(const deps_xy *xy, size_t point_count,
                              const deps_edge *edges, size_t edge_count,
                              unsigned *scratch, size_t capacity, size_t *peak, deps_output *triangles);

namespace {
using Triangle = std::array<int, 3>;
constexpr Triangle sentinel{-91, -92, -93};
using coacd::cdt_capture::Header;

struct Cap {
    std::vector<deps_xy> points;
    std::vector<deps_edge> edges;
    std::vector<Triangle> expected;
    deps_status status = DEPS_OK;
};

struct Stats {
    size_t calls = 0, points = 0, edges = 0, triangles = 0, declines = 0;
    size_t largest = 0, peak = 0, split = 0, retries = 0;
};

struct Replay {
    std::array<unsigned, 4097> scratch; // One extra slot for the guard.
    std::vector<Triangle> output;

    bool check(const Cap &cap, Stats &stats, bool check_short)
    {
        ++stats.calls;
        const auto *xy = cap.points.data();
        const auto *edges = cap.edges.data();
        const size_t np = cap.points.size(), ne = cap.edges.size();
        output.assign(cap.expected.size() + 2, sentinel);
        const deps_output descriptor{output.data(), 1, output.size(), nullptr, nullptr};
        auto out = descriptor;
        const auto oracle = deps_cdt_cap(xy, np, edges, ne, &out);
        auto matches = [&] {
            return out.size == cap.expected.size() + 1 && output.front() == sentinel && output.back() == sentinel &&
                std::equal(cap.expected.begin(), cap.expected.end(), output.begin()+1);
        };
        if (oracle != cap.status || !matches()) return false;

        auto run = [&](size_t capacity, size_t &peak) {
            std::fill(output.begin(), output.end(), sentinel);
            out = descriptor;
            return cdt_flip_arena_cap(xy, np, edges, ne, scratch.data(), capacity, &peak, &out);
        };
        size_t peak = 0;
        if (run(scratch.size()-1, peak) != oracle || !matches()) return false;
        if (oracle == DEPS_NO_RESULT) ++stats.declines;
        if (peak && (check_short || peak > stats.peak)) {
            const size_t canary_index = peak - 1;
            scratch[canary_index] = 0x7431da8fu;
            size_t used = scratch.size()+1;
            if (run(peak-1, used) != DEPS_OUT_OF_MEMORY || used != scratch.size()+1 ||
                out.size != 1 || !std::all_of(output.begin(), output.end(), [](const auto &t) { return t == sentinel; }) ||
                scratch[canary_index] != 0x7431da8fu) return false;
            scratch[peak] = 0x79e2c6b3u;
            if (run(peak, used) != DEPS_OK || used != peak || !matches() || scratch[peak] != 0x79e2c6b3u) return false;
            ++stats.retries;
        }
        stats.peak = std::max(stats.peak, peak);
        stats.points += np;
        stats.edges += ne;
        stats.triangles += cap.expected.size();
        stats.largest = std::max(stats.largest, np);
        for (const auto &triangle : cap.expected) {
            if (std::any_of(triangle.begin(), triangle.end(), [&](int v) { return v > int(np); })) { ++stats.split; break; }
        }
        return true;
    }
};

bool read_capture(std::FILE *file, Replay &replay, Stats &stats)
{
    if (std::fseek(file, 0, SEEK_END)) return false;
    const long length = std::ftell(file);
    if (length < long(sizeof(coacd::cdt_capture::magic)) || length > long(coacd::cdt_capture::limit) ||
        std::fseek(file, 0, SEEK_SET)) return false;
    size_t left = static_cast<size_t>(length);
    auto read = [&](void *data, size_t width, size_t count) {
        if (count > left / width || (count && std::fread(data, width, count, file) != count)) return false;
        left -= count * width;
        return true;
    };
    constexpr auto &expected_magic = coacd::cdt_capture::magic;
    char magic[sizeof expected_magic];
    if (!read(magic, 1, sizeof magic) || std::memcmp(magic, expected_magic, sizeof magic)) return false;

    Cap cap;
    while (left) {
        Header header;
        if (!read(&header, sizeof header, 1) || (header.status != DEPS_OK && header.status != DEPS_NO_RESULT) ||
            (header.status == DEPS_NO_RESULT && header.triangles)) return false;
        auto read_rows = [&](auto &rows, size_t count) {
            const size_t width = sizeof(typename std::remove_reference_t<decltype(rows)>::value_type);
            if (count > left / width) return false;
            rows.resize(count);
            return read(rows.data(), width, count);
        };
        if (!read_rows(cap.points, header.points) || !read_rows(cap.edges, header.edges) ||
            !read_rows(cap.expected, header.triangles)) return false;
        for (const auto &p : cap.points) if (!std::isfinite(p.x) || !std::isfinite(p.y)) return false;
        for (const auto &edge : cap.edges)
            if (edge.first < 1 || uint32_t(edge.first) > header.points ||
                edge.second < 1 || uint32_t(edge.second) > header.points) return false;
        cap.status = static_cast<deps_status>(header.status);
        if (!replay.check(cap, stats, false)) return false;
    }
    return stats.calls != 0;
}

bool synthetic(Replay &replay, Stats &stats)
{
    const std::vector<deps_xy> square{{0, 0}, {1, 0}, {1, 1}, {0, 1}};
    const std::vector<deps_edge> cross{{1, 2}, {2, 3}, {3, 4}, {4, 1}, {3, 1}, {4, 2}};
    auto verify = [&](Cap cap, bool allow_decline, bool allow_success) {
        auto out = coacd::deps_detail::output(cap.expected);
        cap.status = deps_cdt_cap(cap.points.data(), cap.points.size(), cap.edges.data(), cap.edges.size(), &out);
        if (!(allow_decline && cap.status == DEPS_NO_RESULT) && !(allow_success && cap.status == DEPS_OK)) return false;
        cap.expected.resize(out.size);
        return replay.check(cap, stats, true);
    };
    if (!verify({{}, {}, {}}, true, false) ||
        !verify({{{0,0}, {1,0}, {1,1}, {0,1}, {1,0}}, {}, {}}, true, false) ||
        !verify({square, cross, {}}, false, true) || stats.split != 1 ||
        !verify({square, {{2, 1}, {1, 2}, {1, 3}, {3, 1}}, {}}, false, true) ||
        !verify({{{0,0}, {1,0}, {1,1}, {0,1}, {0.5, 2e-17}}, {{1, 2}, {4, 5}}, {}}, false, true)) return false;

    // Cross, repeat, and pass constraints through existing vertices in a
    // deterministic series. A vendor decline is itself part of the oracle.
    std::mt19937 rng(76491);
    for (unsigned trial = 0; trial < 64; ++trial) {
        Cap cap{{{0,0}, {8,0}, {8,8}, {0,8}}, {{1,2}, {2,1}, {1,3}, {1,3}, {2,4}, {3,4}}, {}};
        if (trial % 2) cap.points.push_back({4, 0});
        for (unsigned i = 0; i < 12; ++i) {
            const double x = (rng()%100000 + 1)*0.000079;
            const double y = (rng()%100000 + 1)*0.000079;
            cap.points.push_back({x, y});
        }
        if (!verify(std::move(cap), true, true)) return false;
    }
    return true;
}

void report(int file, const Stats &stats)
{
    std::printf("%d\t%zu\t%zu\t%zu\t%zu\t%zu\t%zu\t%zu\t%zu\t%zu\n", file, stats.calls,
                stats.points, stats.edges, stats.triangles, stats.declines, stats.split, stats.largest,
                stats.peak, stats.retries);
}
}

int main(int argc, char **argv)
{
    if (argc == 2 && std::strcmp(argv[1], "--help") == 0) {
        std::puts("Usage: cdt-cap-replay [CAPTURE.bin ...]\nVerify synthetic caps and optional local captures. TSV file index 0 is synthetic.");
        return 0;
    }
    Replay replay;
    Stats stats;
    if (!synthetic(replay, stats)) {
        std::fprintf(stderr, "CDT synthetic comparison failed at case %zu\n", stats.calls);
        return 1;
    }
    std::puts("file\tcalls\tpoints\tedges\ttriangles\tdeclines\tcaps_with_inserted_vertices\tmax_points\tpeak_flip_ids\tshort_span_checks");
    report(0, stats);
    for (int i = 1; i < argc; ++i) {
        const std::unique_ptr<std::FILE, decltype(&std::fclose)> file(std::fopen(argv[i], "rb"), std::fclose);
        stats = {};
        if (!file || !read_capture(file.get(), replay, stats)) {
            std::fprintf(stderr, "CDT capture %d: invalid input or exact replay failed near cap %zu\n", i, stats.calls);
            return 1;
        }
        report(i, stats);
    }
}
