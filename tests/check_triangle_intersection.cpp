#ifdef COACD_INTERSECTION_REFERENCE
#include <limits>
#include <utility>
#include "intersection.h" // From 22d0457, not the candidate include path.
#else
#include "triangle_intersection.h"
#endif

#include <array>
#include <cmath>
#include <cstdint>
#include <cstdio>
#include <stdexcept>
#include <string_view>

namespace {
using Point = std::array<float, 3>;
using Triangle = std::array<Point, 3>;
constexpr Triangle base{{{0, 0, 0}, {2, 0, 0}, {0, 2, 0}}};
constexpr Triangle line{{{0.25f, 0.25f, 0}, {0.5f, 0.25f, 0}, {0.75f, 0.25f, 0}}};

enum Result { separate, intersect, no_normals, unresolved_coplanar, unexpected_error };

Result check(const Triangle &a, const Triangle &b)
{
    try {
#ifdef COACD_INTERSECTION_REFERENCE
        return threeyd::moeller::TriangleIntersects<Point>::triangle(a[0], a[1], a[2], b[0], b[1], b[2]) ? intersect : separate;
#else
        switch (triangle_intersects(a[0].data(), a[1].data(), a[2].data(), b[0].data(), b[1].data(), b[2].data())) {
        case TRIANGLE_SEPARATE: return separate;
        case TRIANGLE_INTERSECTS: return intersect;
        case TRIANGLE_NO_NORMALS: return no_normals;
        case TRIANGLE_UNRESOLVED_COPLANAR: return unresolved_coplanar;
        }
        return unexpected_error;
#endif
    } catch (const std::logic_error &error) {
        const std::string_view message = error.what();
        if (message == "unexpected code path was hit") return no_normals;
        if (message == "triangles are coplanar (!?). This is an ERROR, as this case should have been dealt with by the caller")
            return unresolved_coplanar;
        return unexpected_error;
    }
}

struct Case { Triangle other; Result expected; };
constexpr Case cases[] = {
    {{{{0.25f, 0.25f, 0}, {1, 0.25f, 0}, {0.25f, 1, 0}}}, intersect},
    {{{{3, 3, 0}, {4, 3, 0}, {3, 4, 0}}}, separate},
    {{{{0.5f, 0.5f, -1}, {0.5f, 0.5f, 1}, {0.5f, 1.5f, 0}}}, intersect},
    {{{{2.5f, 0.5f, -1}, {2.5f, 0.5f, 1}, {2.5f, 1.5f, 0}}}, separate},
    {{{{0.5f, 0.5f, 0}, {0.5f, 1, 1}, {0.5f, 1.5f, 1}}}, intersect},
    {{{{0.25f, 0.25f, 1e-4f}, {1, 0.25f, 1e-4f}, {0.25f, 1, 1e-4f}}}, separate},
    {{{{0.25f, 0.25f, 1e-8f}, {1, 0.25f, 1e-8f}, {0.25f, 1, 1e-8f}}}, intersect},
    {line, intersect},
};

uint32_t next(uint32_t &s)
{
    s ^= s << 13;
    s ^= s >> 17;
    s ^= s << 5;
    return s;
}

float sample(uint32_t &s)
{
    return float(int(next(s) % 513) - 256) / 64.0f;
}

void digest()
{
    uint32_t rng = 0x359a79f3;
    for (unsigned kind = 0; kind < 6; ++kind) {
        std::array<unsigned, 5> counts{};
        uint64_t hash = UINT64_C(14695981039346656037);
        for (unsigned i = 0; i < 20000; ++i) {
            Triangle a, b;
            for (auto *triangle : {&a, &b})
                for (auto &v : *triangle)
                    for (auto &x : v) x = sample(rng);
            switch (kind) {
            case 1: // Coplanar projections on each coordinate plane.
                for (auto *triangle : {&a, &b})
                    for (auto &v : *triangle) v[i % 3] = 0.0f;
                break;
            case 2: // Near-coplanar, with signed offsets straddling the tolerance.
                for (auto *triangle : {&a, &b})
                    for (auto &v : *triangle) v[i % 3] = std::ldexp(v[i % 3], -int(15 + i % 12));
                break;
            case 3: // Degenerate line against a regular triangle, in both directions.
                b[2] = b[0];
                break;
            case 4: // Near-collinear edges at different scales.
                b[2] = b[0];
                b[2][i % 3] += std::ldexp(1.0f, -int(10 + i % 18));
                break;
            case 5: // Uniformly scaled triangles, expanding and contracting.
                for (auto *triangle : {&a, &b})
                    for (auto &v : *triangle)
                        for (auto &x : v) x = std::ldexp(x, int(i % 49) - 24);
                break;
            }
            for (auto value : {check(a, b), check(b, a)}) {
                ++counts[value];
                hash = (hash ^ value) * UINT64_C(1099511628211);
            }
        }
        std::printf("%u %016llx %u %u %u %u %u\n", kind, static_cast<unsigned long long>(hash),
                    counts[0], counts[1], counts[2], counts[3], counts[4]);
    }
}
}

int main(int argc, char **argv)
{
    for (size_t i = 0; i < std::size(cases); ++i) {
        const auto &c = cases[i];
        const auto forward = check(base, c.other), reverse = check(c.other, base);
        if (forward != c.expected || reverse != c.expected) {
            std::fprintf(stderr, "Triangle predicate case %zu: %d/%d, expected %d\n", i, forward, reverse, c.expected);
            return 1;
        }
    }
    if (check(line, line) != no_normals) return 1;
    if (argc == 2 && std::string_view(argv[1]) == "--digest") digest();
    return 0;
}
