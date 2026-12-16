#include "deps.h"

#include <algorithm>
#include <array>
#include <bit>
#include <cmath>
#include <cstddef>
#include <cstdint>
#include <cstdio>
#include <tuple>
#include <vector>

namespace {
using Point = std::array<double, 4>; // Padded input rows.
using XYZ = std::array<double, 3>;
using Triangle = std::array<int, 3>;
constexpr XYZ point_prefix{91, 92, 93};
constexpr Triangle face_prefix{-11, -12, -13};

struct Fixture {
    const char *name;
    std::vector<Point> rows;
};

std::vector<Fixture> fixtures()
{
    std::vector<Fixture> result{
        {"empty", {}},
        {"duplicates", {{1, 2, 3}, {1, 2, 3}, {1, 2, 3}}},
        {"line", {{0, 0, 0}, {1, 2, -3}, {-2, -4, 6}, {2, 4, -6}, {1, 2, -3}}},
        {"plane", {{-1, -2, 0}, {1, -2, 0}, {1, 2, 0}, {-1, 2, 0}, {0, 0, 0}}},
        {"tetra", {{0, 0, 0}, {1, 0, 0}, {0, 1, 0}, {0, 0, 1}}},
        {"thin-tetra", {{0, 0, 0}, {1, 0, 0}, {0, 1, 0}, {.25, .25, 1e-10}}},
        {"cube", {{-1, -1, -1}, {1, -1, -1}, {-1, 1, -1}, {1, 1, -1},
                  {-1, -1, 1}, {1, -1, 1}, {-1, 1, 1}, {1, 1, 1}}},
    };
    uint32_t rng = 0x14967f3du;
    auto axis = [&] {
        rng ^= rng << 13; rng ^= rng >> 17; rng ^= rng << 5;
        return static_cast<double>(rng & 0xffffu) / 32768 - 1;
    };
    for (const auto &[name, n, shell] : std::array{
             std::tuple{"cloud-34", 34, false}, std::tuple{"cloud-512", 512, false},
             std::tuple{"shell-256", 256, true}, std::tuple{"shell-2048", 2048, true},
             std::tuple{"cloud-8192", 8192, false}}) {
        auto &rows = result.emplace_back(Fixture{name, {}}).rows;
        while (rows.size() < static_cast<size_t>(n)) {
            const double x = axis(), y = axis(), z = axis();
            const double squared = x*x + y*y + z*z;
            if (squared == 0 || (shell && squared > 1)) continue;
            const double scale = shell ? 1 / std::sqrt(squared) : 1;
            rows.push_back({x*scale, y*scale, z*scale, static_cast<double>(rows.size())});
        }
    }
    for (unsigned i = 0; i < 256; ++i) {
        auto &rows = result.emplace_back(Fixture{"generated", {}}).rows;
        const size_t count = 2 + (rng % 300);
        for (size_t j = 0; j < count; ++j) {
            const double x = axis(), y = axis(), z = axis();
            if (j > 0 && (j + i) % 7 == 0) rows.push_back(rows[j - 1]);
            else rows.push_back({x, i % 5 == 0 ? x : y, i % 3 == 0 ? 0.0 : z, double(j)});
        }
    }
    return result;
}

constexpr uint64_t fnv_offset = UINT64_C(14695981039346656037);
void mix(uint64_t &hash, uint64_t word, int bytes)
{
    for (int i = 0; i < bytes; ++i) {
        hash = (hash ^ (word & 0xffu)) * UINT64_C(1099511628211);
        word >>= 8;
    }
}

struct Output {
    explicit Output(size_t n) : points(n + 1), triangles(2*n + 1) { reset(); }
    std::vector<XYZ> points;
    std::vector<Triangle> triangles;
    deps_output point_rows{}, triangle_rows{};

    void reset()
    {
        std::fill(points.begin(), points.end(), point_prefix);
        std::fill(triangles.begin(), triangles.end(), face_prefix);
        point_rows = {points.data(), 1, points.size(), nullptr, nullptr};
        triangle_rows = {triangles.data(), 1, triangles.size(), nullptr, nullptr};
    }

    bool untouched() const
    {
        return point_rows.size == 1 && triangle_rows.size == 1 &&
            std::all_of(points.begin(), points.end(), [](const XYZ &p) { return p == point_prefix; }) &&
            std::all_of(triangles.begin(), triangles.end(), [](const Triangle &f) { return f == face_prefix; });
    }

    bool sane() const
    {
        if (point_rows.size == 0 || point_rows.size > point_rows.capacity ||
            triangle_rows.size == 0 || triangle_rows.size > triangle_rows.capacity ||
            points[0] != point_prefix || triangles[0] != face_prefix) return false;
        for (size_t i = 1; i < point_rows.size; ++i)
            for (double v : points[i]) if (!std::isfinite(v)) return false;
        for (size_t i = 1; i < triangle_rows.size; ++i) {
            const auto [a, b, c] = triangles[i];
            if (a == b || b == c || c == a) return false;
            for (int index : triangles[i])
                if (index < 0 || static_cast<size_t>(index) >= point_rows.size - 1) return false;
        }
        return true;
    }

    uint64_t digest() const
    {
        uint64_t hash = fnv_offset;
        mix(hash, point_rows.size - 1, 8);
        for (size_t i = 1; i < point_rows.size; ++i)
            for (double v : points[i]) mix(hash, std::bit_cast<uint64_t>(v), 8);
        mix(hash, triangle_rows.size - 1, 8);
        for (size_t i = 1; i < triangle_rows.size; ++i)
            for (int v : triangles[i]) mix(hash, static_cast<uint32_t>(v), 4);
        return hash;
    }
};

bool check(deps_rows input, unsigned char *scratch, size_t capacity, uint64_t &digest)
{
    Output out(input.count);
    auto run = [&](void *data, size_t bytes, size_t &used) {
        return deps_local_hull(input, data, bytes, &out.point_rows, &out.triangle_rows, &used);
    };
    size_t used = capacity + 1;
    if (run(scratch, capacity, used) != DEPS_OK || used > capacity || !out.sane()) return false;
    digest = out.digest();
    if (!input.count) return used == 0 && out.untouched();
    if (!used) return false;
    const size_t point_count = out.point_rows.size, triangle_count = out.triangle_rows.size;
    out.reset();
    size_t sentinel = capacity + 1;
    auto fails = [&](void *data, size_t bytes, deps_status status) {
        return run(data, bytes, sentinel) == status && sentinel == capacity + 1 && out.untouched();
    };
    if (!fails(scratch + 1, used, DEPS_ERROR)) return false;
    for (size_t bytes : {size_t(0), used / 2, used - 1})
        if (!fails(scratch, bytes, DEPS_OUT_OF_MEMORY)) return false;
    out.point_rows.capacity = point_count - 1;
    if (!fails(scratch, used, DEPS_OUT_OF_MEMORY)) return false;
    out.point_rows.capacity = point_count;
    if (triangle_count > 1) {
        out.triangle_rows.capacity = triangle_count - 1;
        if (!fails(scratch, used, DEPS_OUT_OF_MEMORY)) return false;
    }
    out.triangle_rows.capacity = triangle_count;
    return run(scratch, used, sentinel) == DEPS_OK && sentinel == used && out.sane() && out.digest() == digest;
}
}

int main()
{
    // Freeze the original vendor hull's ordered bytes, captured on x86-64
    // Windows and Linux before its removal. No vendor code is linked here.
    constexpr uint64_t expected = UINT64_C(0xd3d603eb5e5f3b25);
    std::vector<std::max_align_t> arena((2u << 20) / sizeof(std::max_align_t));
    uint64_t corpus = fnv_offset;
    size_t index = 0;
    for (const Fixture &fixture : fixtures()) {
        const deps_rows input{fixture.rows.data(), fixture.rows.size(), sizeof(Point)};
        uint64_t digest;
        if (!check(input, reinterpret_cast<unsigned char *>(arena.data()), arena.size() * sizeof(arena[0]), digest)) {
            std::fprintf(stderr, "Hull contract failed at fixture %zu (%s)\n", index, fixture.name);
            return 1;
        }
        mix(corpus, digest, 8);
        ++index;
    }
    if (corpus != expected) {
        std::fprintf(stderr, "Ordered hull digest changed: %016llx\n", static_cast<unsigned long long>(corpus));
        return 1;
    }
    return 0;
}
