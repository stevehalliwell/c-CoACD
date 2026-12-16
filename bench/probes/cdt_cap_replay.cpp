// Verify exact cap status and ordered rows against pinned CDT and a local
// capture. No timing: validation also exercises short-span failure and retry.
#define COACD_DEFINE_NEW_PROBE
#include "allocation_scope.h"
#include "cdt_cap_arena.h"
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
    size_t largest = 0, split = 0, flip_retries = 0, arena_retries = 0;
    unsigned long long successful_vendor_new = 0;
    cdt_cap_usage peak{};
};

// Keep harness allocations, output sizing, and retries out of the vendor
// total. Ordinary operator new does not count C++ exception-runtime malloc.
template<class Call> auto count_new(Call call, unsigned long long &requests)
{
    using namespace allocation_probe;
    totals[other] = {};
    active = true;
    const auto result = call();
    active = false;
    requests = totals[other].requests;
    return result;
}

struct Replay {
    static constexpr size_t flip_capacity = 4096, arena_capacity = 4u << 20;
    std::array<unsigned, flip_capacity+1> flips; // One extra slot for the guard.
    std::unique_ptr<unsigned char[]> arena = std::make_unique_for_overwrite<unsigned char[]>(arena_capacity+1);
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
        unsigned long long vendor_new = 0;
        const auto oracle = count_new([&] { return deps_cdt_cap(xy, np, edges, ne, &out); }, vendor_new);
        if (oracle == DEPS_OK) {
            if (vendor_new == 0) return false; // Positive control: interposition is live.
            stats.successful_vendor_new += vendor_new;
        }
        auto matches = [&] {
            return out.size == cap.expected.size() + 1 && output.front() == sentinel && output.back() == sentinel &&
                std::equal(cap.expected.begin(), cap.expected.end(), output.begin()+1);
        };
        if (oracle != cap.status || !matches()) return false;

        auto run = [&](size_t flip_cap, size_t arena_bytes, cdt_cap_usage &used, size_t capacity = SIZE_MAX) {
            std::fill(output.begin(), output.end(), sentinel);
            out = descriptor;
            out.capacity = std::min(out.capacity, capacity);
            // The fixed-output candidate must never ask the caller to grow.
            out.grow = [](void *, size_t) -> void * { std::abort(); };
            unsigned long long arena_new = 0;
            const auto status = count_new([&] {
                return cdt_arena_cap(xy, np, edges, ne, {flips.data(), flip_cap, arena.get(), arena_bytes}, &used, &out);
            }, arena_new);
            if (arena_new) {
                std::fprintf(stderr, "CDT arena call made %llu ordinary new requests\n", arena_new);
                return DEPS_ERROR;
            }
            return status;
        };
        cdt_cap_usage peak{};
        if (run(flip_capacity, arena_capacity, peak) != oracle || !matches()) return false;
        if (oracle == DEPS_NO_RESULT) ++stats.declines;
        const bool test_flip = peak.flip_ids && (check_short || peak.flip_ids > stats.peak.flip_ids);
        const bool test_arena = peak.arena_bytes && (check_short || peak.arena_bytes > stats.peak.arena_bytes);
        if (test_flip || test_arena) {
            constexpr cdt_cap_usage unused{flip_capacity+1, arena_capacity+1};
            cdt_cap_usage used = unused;
            const auto unchanged = [&] {
                return used.flip_ids == unused.flip_ids && used.arena_bytes == unused.arena_bytes && out.size == 1 &&
                       std::all_of(output.begin(), output.end(), [](const auto &t) { return t == sentinel; });
            };
            if (test_flip) {
                flips[peak.flip_ids-1] = 0x7431da8fu;
                if (run(peak.flip_ids-1, arena_capacity, used) != DEPS_OUT_OF_MEMORY || !unchanged() ||
                    flips[peak.flip_ids-1] != 0x7431da8fu) return false;
                ++stats.flip_retries;
            }
            if (test_arena) {
                arena[peak.arena_bytes-1] = 0xa6u;
                if (run(flip_capacity, peak.arena_bytes-1, used) != DEPS_OUT_OF_MEMORY || !unchanged() ||
                    arena[peak.arena_bytes-1] != 0xa6u) return false;
                ++stats.arena_retries;
            }
            if (check_short) {
                // Cross multiple allocation sites, not just the final high-water request.
                for (size_t bytes = 0; bytes < peak.arena_bytes; bytes = bytes ? 2*bytes : 1)
                    if (run(flip_capacity, bytes, used) != DEPS_OUT_OF_MEMORY || !unchanged()) return false;
                for (size_t ids = 0; ids < peak.flip_ids; ++ids)
                    if (run(ids, arena_capacity, used) != DEPS_OUT_OF_MEMORY || !unchanged()) return false;
                if (!cap.expected.empty() &&
                    (run(peak.flip_ids, peak.arena_bytes, used, cap.expected.size()) != DEPS_OUT_OF_MEMORY || !unchanged()))
                    return false;
            }
            flips[peak.flip_ids] = 0x79e2c6b3u;
            arena[peak.arena_bytes] = 0xb9u;
            if (run(peak.flip_ids, peak.arena_bytes, used, cap.expected.size()+1) != DEPS_OK || !matches() ||
                used.flip_ids != peak.flip_ids || used.arena_bytes != peak.arena_bytes ||
                flips[peak.flip_ids] != 0x79e2c6b3u || arena[peak.arena_bytes] != 0xb9u) return false;
        }
        stats.peak.flip_ids = std::max(stats.peak.flip_ids, peak.flip_ids);
        stats.peak.arena_bytes = std::max(stats.peak.arena_bytes, peak.arena_bytes);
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
    Triangle guard = sentinel;
    deps_output out{&guard, 0, 1, nullptr, nullptr};
    cdt_cap_usage used{43, 57};
    if (cdt_arena_cap(square.data(), square.size(), nullptr, 0,
        {replay.flips.data(), Replay::flip_capacity, replay.arena.get()+1, Replay::arena_capacity}, &used, &out) != DEPS_ERROR ||
        used.flip_ids != 43 || used.arena_bytes != 57 || out.size || guard != sentinel) return false;
    const deps_edge bad_edge{1, 5};
    const cdt_cap_buffers scratch{replay.flips.data(), Replay::flip_capacity, replay.arena.get(), Replay::arena_capacity};
    deps_xy bad_point[]{square[0], square[1], {INFINITY, 1.0}};
    if (cdt_arena_cap(square.data(), square.size(), &bad_edge, 1, scratch, &used, &out) != DEPS_ERROR ||
        cdt_arena_cap(bad_point, 3, nullptr, 0, scratch, &used, &out) != DEPS_ERROR ||
        cdt_arena_cap(square.data(), SIZE_MAX, nullptr, 0, scratch, &used, &out) != DEPS_ERROR ||
        used.flip_ids != 43 || used.arena_bytes != 57 || out.size || guard != sentinel) return false;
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
    Cap grid;
    for (int y = 0; y < 11; ++y)
        for (int x = 0; x < 11; ++x) grid.points.push_back({double(x), double(y)});
    grid.edges = {{1, 121}, {11, 111}, {23, 109}, {2, 45}};
    return verify(std::move(grid), false, true);
}

void report(int file, const Stats &stats)
{
    std::printf("%d\t%zu\t%zu\t%zu\t%zu\t%zu\t%zu\t%zu\t%zu\t%zu\t%zu\t%zu\t%llu\n", file, stats.calls,
                stats.points, stats.edges, stats.triangles, stats.declines, stats.split, stats.largest,
                stats.peak.flip_ids, stats.peak.arena_bytes, stats.flip_retries, stats.arena_retries,
                stats.successful_vendor_new);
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
    std::puts("file\tcalls\tpoints\tedges\ttriangles\tdeclines\tcaps_with_inserted_vertices\tmax_points\tpeak_flip_ids\tpeak_arena_bytes\tshort_flip_checks\tshort_arena_checks\tsuccessful_vendor_new");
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
