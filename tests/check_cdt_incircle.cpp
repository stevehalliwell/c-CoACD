#include "cdt_incircle.h"
#include "predicates.h"

#include <array>
#include <bit>
#include <cmath>
#include <cstdint>
#include <cstdio>
#include <limits>

extern "C" double incircle_c99(const double *);

namespace {
using Points = std::array<double, 8>;

uint32_t draw(uint32_t &state)
{
    state ^= state << 13;
    state ^= state >> 17;
    state ^= state << 5;
    return state;
}

bool check(const Points &p, unsigned trial)
{
    const double expected = predicates::adaptive::incircle(p.data(), p.data() + 2, p.data() + 4, p.data() + 6);
    const double actual = incircle_c99(p.data());
    const double inlined = cdt_incircle(p[0], p[1], p[2], p[3], p[4], p[5], p[6], p[7]);
    if (std::bit_cast<uint64_t>(expected) == std::bit_cast<uint64_t>(actual) &&
        std::bit_cast<uint64_t>(expected) == std::bit_cast<uint64_t>(inlined)) return true;
    std::fprintf(stderr, "In-circle bits changed at trial %u: pinned=%a, C99=%a, C++ inline=%a\n",
                 trial, expected, actual, inlined);
    for (double value : p) std::fprintf(stderr, "%a ", value);
    std::fputc('\n', stderr);
    return false;
}
}

int main()
{
    const double infinity = std::numeric_limits<double>::infinity();
    uint32_t state = 0x28b3a5d1u;
    for (unsigned trial = 0; trial < 150000; ++trial) {
        Points p;
        const int exponent = int(draw(state) % 401) - 200;
        const double r = std::ldexp(1.0, exponent);
        const double s = std::ldexp(1.0, exponent - (1 + int(draw(state) % 75)));
        const double t = std::ldexp(1.0, exponent + int(draw(state) % 40));
        switch (trial % 6) {
        case 0:
            for (auto &value : p) value = r * (int(draw(state) % 65537) - 32768) / 32768.0;
            break;
        case 1:
            p = {r, 0, 0, r, -r, 0, 0, -r};
            if ((trial / 6) % 2) p[7] = std::nextafter(p[7], 0.0);
            break;
        case 2:
            // Exact cocircular rectangle with nonzero subtraction tails.
            p = {s, -s, t, -s, t, r, s, r};
            break;
        case 3:
            // Round one corner to either side of the circle.
            p = {s, s, t, s, t, r, s, std::nextafter(r, (trial / 6) % 2 ? infinity : 0.0)};
            break;
        case 4:
            // Perturbed circles not aligned with coordinate axes.
            p = {3*r+s, 4*r+s, -4*r+s, 3*r+s, -3*r+s, -4*r+s, 4*r+s, -3*r+s};
            if ((trial / 6) % 2) p[6] = std::nextafter(p[6], infinity);
            break;
        default:
            for (auto &value : p) value = double(int(draw(state) % 17) - 8) * s;
        }
        // Alternate winding, and move the query point across all positions.
        const unsigned rotation = draw(state) % 4;
        Points ordered;
        for (unsigned i = 0; i < 4; ++i) {
            const unsigned j = (rotation + ((trial & 1) ? i : 4 - i)) % 4;
            ordered[2*i] = p[2*j];
            ordered[2*i+1] = p[2*j+1];
        }
        if (!check(ordered, trial)) return 1;
    }
    for (unsigned i = 0; i < 4; ++i)
        if (!cdt_incircle_stages[i]) {
            std::fprintf(stderr, "In-circle test missed stage %u\n", i);
            return 1;
        }
    std::printf("CDT in-circle: 150000 bit-exact inputs, stage exits %lu/%lu/%lu/%lu (two calls/input)\n",
                cdt_incircle_stages[0], cdt_incircle_stages[1], cdt_incircle_stages[2], cdt_incircle_stages[3]);
}
