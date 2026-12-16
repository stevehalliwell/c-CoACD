#include "quickhull_arena.h"

#include <algorithm>
#include <array>
#include <chrono>
#include <cmath>
#include <cstdint>
#include <cstdio>
#include <cstring>
#include <limits>
#include <memory>
#include <vector>

namespace {
using Point = std::array<double, 4>;
using XYZ = std::array<double, 3>;
using Triangle = std::array<int, 3>;
constexpr XYZ point_sentinel{81, 82, 83};
constexpr Triangle triangle_sentinel{-11, -12, -13};

struct Output {
    // The float oracle can exceed 2N triangles on near-collinear inputs.
    explicit Output(size_t n) : xyz(n+1, point_sentinel), triangles(std::max(size_t(5), 4*n+1), triangle_sentinel) { reset(); }
    std::vector<XYZ> xyz;
    std::vector<Triangle> triangles;
    deps_output points{}, faces{};

    void reset()
    {
        points = {xyz.data(), 1, xyz.size(), nullptr, nullptr};
        faces = {triangles.data(), 1, triangles.size(), nullptr, nullptr};
    }

    void poison()
    {
        reset();
        std::fill(xyz.begin(), xyz.end(), point_sentinel);
        std::fill(triangles.begin(), triangles.end(), triangle_sentinel);
    }

    bool unchanged() const
    {
        return points.size == 1 && faces.size == 1 &&
            std::all_of(xyz.begin(), xyz.end(), [](const XYZ &p) { return p == point_sentinel; }) &&
            std::all_of(triangles.begin(), triangles.end(), [](const Triangle &t) { return t == triangle_sentinel; });
    }
};

bool equal(const Output &a, const Output &b)
{
    return a.points.size == b.points.size && a.faces.size == b.faces.size &&
        std::memcmp(a.xyz.data(), b.xyz.data(), a.points.size * sizeof(XYZ)) == 0 &&
        std::memcmp(a.triangles.data(), b.triangles.data(), a.faces.size * sizeof(Triangle)) == 0;
}

enum class Shape { volume, shell, plane, line, thin, duplicates, facets };
struct Fixture { const char *name; size_t count; Shape shape; };
constexpr Fixture fixtures[] = {
    {"volume-64", 64, Shape::volume}, {"volume-512", 512, Shape::volume},
    {"volume-2048", 2048, Shape::volume}, {"volume-8192", 8192, Shape::volume},
    {"shell-128", 128, Shape::shell}, {"shell-512", 512, Shape::shell},
    {"shell-2048", 2048, Shape::shell}, {"plane-512", 512, Shape::plane},
    {"line-500", 500, Shape::line}, {"thin-512", 512, Shape::thin},
    {"duplicates-512", 512, Shape::duplicates}, {"facets-4096", 4096, Shape::facets},
};

uint32_t random(uint32_t &state)
{
    state ^= state << 13; state ^= state >> 17; state ^= state << 5;
    return state;
}

std::vector<Point> input_of(size_t count, Shape shape, uint32_t seed)
{
    auto axis = [&] { return double(random(seed) & 0xffffffu) / 8388608.0 - 1; };
    std::vector<Point> input;
    input.reserve(count);
    while (input.size() < count) {
        double x = axis(), y = axis(), z = axis();
        switch (shape) {
            case Shape::volume: break;
            case Shape::shell: {
                const double length_sq = x*x + y*y + z*z;
                if (length_sq == 0 || length_sq > 1) continue;
                const double scale = 1 / std::sqrt(length_sq);
                x *= scale; y *= scale; z *= scale;
                break;
            }
            case Shape::plane: z = 0; break;
            case Shape::line: y = 2*x; z = 3*x; break;
            case Shape::thin: z *= 1e-5; break;
            case Shape::duplicates:
                if (input.size() % 5 != 0) { input.push_back(input.back()); continue; }
                break;
            case Shape::facets:
                if (x > 0.45) x = 0.45;
                if (y < -0.5) y = -0.5;
                if (z > 0.6) z = 0.6;
                break;
        }
        input.push_back({x, y, z, double(input.size())});
    }
    return input;
}

using Workspace = std::unique_ptr<deps_quickhull_workspace, decltype(&deps_quickhull_workspace_destroy)>;
constexpr size_t arena_bytes = 4u << 20;

bool check(const char *name, deps_rows input, deps_quickhull_workspace *workspace,
           unsigned char *arena, size_t &used, size_t &declines)
{
    Output oracle(input.count), trial(input.count);
    const auto baseline = deps_quickhull(input, workspace, &oracle.points, &oracle.faces);
    if (baseline != DEPS_OK && baseline != DEPS_NO_RESULT) {
        std::fprintf(stderr, "%s (%zu): unexpected vendor status %d (%zu,%zu)\n", name, input.count,
            baseline, oracle.points.size-1, oracle.faces.size-1);
        return false;
    }
    auto run = [&](void *scratch, size_t bytes, size_t &live) {
        return quickhull_arena(input, scratch, bytes, &trial.points, &trial.faces, &live);
    };
    used = arena_bytes + 1;
    const auto status = run(arena, arena_bytes, used);
    if (status != baseline || !equal(oracle, trial)) {
        std::fprintf(stderr, "%s (%zu): baseline %d (%zu,%zu), arena %d (%zu,%zu)\n", name, input.count,
            baseline, oracle.points.size-1, oracle.faces.size-1, status, trial.points.size-1, trial.faces.size-1);
        if (oracle.points.size == trial.points.size && oracle.faces.size == trial.faces.size) {
            for (size_t i = 1; i < oracle.points.size; ++i) {
                if (std::memcmp(&oracle.xyz[i], &trial.xyz[i], sizeof(XYZ)) == 0) continue;
                std::fprintf(stderr, "first vertex difference at %zu: (%a,%a,%a) vs (%a,%a,%a)\n", i-1,
                    oracle.xyz[i][0], oracle.xyz[i][1], oracle.xyz[i][2], trial.xyz[i][0], trial.xyz[i][1], trial.xyz[i][2]);
                break;
            }
        }
        return false;
    }
    if (status == DEPS_NO_RESULT) {
        ++declines;
        return used == arena_bytes + 1 && trial.unchanged();
    }
    if (!input.count) return used == 0 && trial.unchanged();
    if (used == 0 || used > arena_bytes) return false;
    trial.poison();
    size_t sentinel = arena_bytes + 1;
    auto failure = [&](void *scratch, size_t bytes, deps_status expected) {
        const auto result = run(scratch, bytes, sentinel);
        if (result == expected && sentinel == arena_bytes + 1 && trial.unchanged()) return true;
        std::fprintf(stderr, "%s (%zu): failure contract at %zu bytes, status %d (expected %d)\n",
            name, input.count, bytes, result, expected);
        return false;
    };
    if (!failure(nullptr, 0, DEPS_OUT_OF_MEMORY) || !failure(arena + 1, used, DEPS_ERROR) ||
        !failure(arena, used-1, DEPS_OUT_OF_MEMORY)) return false;
    trial.points.capacity = oracle.points.size-1;
    if (!failure(arena, used, DEPS_OUT_OF_MEMORY)) return false;
    trial.points.capacity = oracle.points.size;
    trial.faces.capacity = oracle.faces.size-1;
    if (!failure(arena, used, DEPS_OUT_OF_MEMORY)) return false;
    trial.faces.capacity = oracle.faces.size;
    deps_hull_counts count{91, 92};
    if (quickhull_arena_prepare(input, arena, used-1, &count, &sentinel) != DEPS_OUT_OF_MEMORY ||
        count.points != 91 || count.triangles != 92 || sentinel != arena_bytes + 1) return false;
    constexpr unsigned char guard = 0xd6;
    const size_t guard_bytes = std::min(size_t(32), arena_bytes - used);
    std::fill_n(arena + used, guard_bytes, guard);
    if (quickhull_arena_prepare(input, arena, used, &count, &sentinel) != DEPS_OK || sentinel != used ||
        count.points != oracle.points.size-1 || count.triangles != oracle.faces.size-1) return false;
    trial.faces.capacity = oracle.faces.size-1;
    if (quickhull_arena_emit(arena, &trial.points, &trial.faces) != DEPS_OUT_OF_MEMORY || !trial.unchanged()) return false;
    trial.faces.capacity = oracle.faces.size;
    const auto exact = quickhull_arena_emit(arena, &trial.points, &trial.faces);
    if (exact == DEPS_OK && equal(oracle, trial) &&
        std::all_of(arena + used, arena + used + guard_bytes, [=](unsigned char byte) { return byte == guard; })) return true;
    std::fprintf(stderr, "%s (%zu): exact-capacity recovery failed at %zu bytes, status %d\n",
        name, input.count, used, exact);
    return false;
}

#ifdef COACD_BENCH_QUICKHULL_ARENA
bool measure(const Fixture &fixture, deps_rows input, deps_quickhull_workspace *workspace, unsigned char *arena,
             size_t used)
{
    if (used > arena_bytes) return true; // Declined, no successful hull to time.
    using Clock = std::chrono::steady_clock;
    constexpr unsigned rounds = 7;
    const size_t repeats = std::clamp(32768 / input.count, size_t(12), size_t(1024));
    Output before(input.count), after(input.count);
    auto oracle = [&] {
        before.reset();
        return deps_quickhull(input, workspace, &before.points, &before.faces);
    };
    auto trial = [&] {
        after.reset();
        return quickhull_arena(input, arena, used, &after.points, &after.faces, nullptr);
    };
    if (oracle() != DEPS_OK || trial() != DEPS_OK || !equal(before, after)) return false;
    bool ok = true;
    auto time = [&](auto run) {
        const auto start = Clock::now();
        for (size_t i = 0; i < repeats; ++i) ok &= run() == DEPS_OK;
        return std::chrono::duration_cast<std::chrono::nanoseconds>(Clock::now() - start).count() / int64_t(repeats);
    };
    std::array<int64_t, rounds> vendor{}, candidate{};
    for (unsigned i = 0; i < rounds; ++i) {
        if (i % 2) candidate[i] = time(trial);
        vendor[i] = time(oracle);
        if (!(i % 2)) candidate[i] = time(trial);
        if (!ok || !equal(before, after)) return false;
    }
    std::sort(vendor.begin(), vendor.end());
    std::sort(candidate.begin(), candidate.end());
    std::printf("%s\t%zu\t%zu\t%zu\t%zu\t%lld\t%lld\t%lld\t%lld\t%lld\t%lld\n",
        fixture.name, input.count, before.points.size-1, before.faces.size-1, used,
        (long long)vendor[rounds/2], (long long)vendor.front(), (long long)vendor.back(),
        (long long)candidate[rounds/2], (long long)candidate.front(), (long long)candidate.back());
    return true;
}
#endif
} // namespace

int main()
{
    deps_quickhull_workspace *handle = nullptr;
    if (deps_quickhull_workspace_create(&handle) != DEPS_OK) return 1;
    const Workspace workspace(handle, deps_quickhull_workspace_destroy);
    auto arena = std::make_unique_for_overwrite<unsigned char[]>(arena_bytes);
    size_t used, declines = 0;
#ifdef COACD_BENCH_QUICKHULL_ARENA
    std::puts("fixture\tinput\tvertices\tfaces\tminimum_scratch_bytes\tvendor_ns_median\tvendor_ns_min\tvendor_ns_max\tarena_ns_median\tarena_ns_min\tarena_ns_max");
#endif
    for (const auto &fixture : fixtures) {
        const auto points = input_of(fixture.count, fixture.shape, 0x14967f3du);
        const deps_rows input{points.data(), points.size(), sizeof(Point)};
        if (!check(fixture.name, input, handle, arena.get(), used, declines)) {
            std::fprintf(stderr, "QuickHull arena check failed at %s\n", fixture.name);
            return 1;
        }
#ifdef COACD_BENCH_QUICKHULL_ARENA
        if (!measure(fixture, input, handle, arena.get(), used)) return 1;
#endif
    }
#ifndef COACD_BENCH_QUICKHULL_ARENA
    uint32_t seed = 0x386fa5f2u;
    for (unsigned i = 0; i < 4096; ++i) {
        const auto count = i < 6 ? i : random(seed) % 300;
        const auto points = input_of(count, static_cast<Shape>(i % 7), seed);
        if (!check("generated", {points.data(), points.size(), sizeof(Point)}, handle, arena.get(), used, declines)) {
            std::fprintf(stderr, "QuickHull arena check failed at generated case %u (seed %u)\n", i, seed);
            return 1;
        }
    }
    Output output(4);
    const Point invalid[] = {{std::numeric_limits<double>::infinity(), 0, 0, 0}};
    used = arena_bytes + 1;
    if (quickhull_arena({invalid, 1, sizeof(Point)}, arena.get(), arena_bytes, &output.points, &output.faces, &used) != DEPS_ERROR ||
        used != arena_bytes + 1 || !output.unchanged()) return 1;
    std::printf("4108 ordered QuickHull comparisons (%zu declines)\n", declines);
#endif
}
