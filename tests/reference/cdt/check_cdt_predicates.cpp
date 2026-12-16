#include "cdt_predicates.h"
#include "CDTUtils.h"
#include "predicates.h"

#include <array>
#include <bit>
#include <cmath>
#include <cstdint>
#include <cstdio>
#include <limits>

extern "C" double incircle_c99(const double *);
extern "C" double orient2d_c99(const double *);

namespace {
using Quad = std::array<double, 8>;
using Tri = std::array<double, 6>;

uint32_t draw(uint32_t &state)
{
    state ^= state << 13;
    state ^= state >> 17;
    state ^= state << 5;
    return state;
}

bool check_circle(const Quad &p, unsigned trial)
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

bool check_orientation(const Tri &p, unsigned trial)
{
    const double expected = predicates::adaptive::orient2d(p.data(), p.data() + 2, p.data() + 4);
    const double actual = orient2d_c99(p.data());
    const double inlined = cdt_orient2d(p[0], p[1], p[2], p[3], p[4], p[5]);
    const double tolerance = 5e-17 * std::hypot(p[2] - p[0], p[3] - p[1]);
    if (std::bit_cast<uint64_t>(expected) == std::bit_cast<uint64_t>(actual) &&
        std::bit_cast<uint64_t>(expected) == std::bit_cast<uint64_t>(inlined) &&
        CDT::classifyOrientation(expected, tolerance) == CDT::classifyOrientation(actual, tolerance)) return true;
    std::fprintf(stderr, "Orientation changed at trial %u: pinned=%a, C99=%a, C++ inline=%a\n",
                 trial, expected, actual, inlined);
    for (double value : p) std::fprintf(stderr, "%a ", value);
    std::fputc('\n', stderr);
    return false;
}

bool test_circle()
{
    const double infinity = std::numeric_limits<double>::infinity();
    uint32_t state = 0x28b3a5d1u;
    for (unsigned trial = 0; trial < 150000; ++trial) {
        Quad p;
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
        Quad ordered;
        for (unsigned i = 0; i < 4; ++i) {
            const unsigned j = (rotation + ((trial & 1) ? i : 4 - i)) % 4;
            ordered[2*i] = p[2*j];
            ordered[2*i+1] = p[2*j+1];
        }
        if (!check_circle(ordered, trial)) return false;
    }
    for (unsigned i = 0; i < 4; ++i)
        if (!cdt_incircle_stages[i]) {
            std::fprintf(stderr, "In-circle test missed stage %u\n", i);
            return false;
        }
    std::printf("CDT in-circle: 150000 bit-exact inputs, stage exits %lu/%lu/%lu/%lu (two calls/input)\n",
                cdt_incircle_stages[0], cdt_incircle_stages[1], cdt_incircle_stages[2], cdt_incircle_stages[3]);
    return true;
}

bool test_orientation()
{
    const double infinity = std::numeric_limits<double>::infinity();
    const double tol = 5e-17;
    for (double t : {tol, std::nextafter(tol, 0.0), std::nextafter(tol, infinity)}) {
        const Tri above{0, 0, 1, 0, 0, t}, below{0, 0, 1, 0, 0, -t};
        if (!check_orientation(above, 0) || !check_orientation(below, 0)) return false;
        const auto left = t > tol ? CDT::PtLineLocation::Left : CDT::PtLineLocation::OnLine;
        const auto right = t > tol ? CDT::PtLineLocation::Right : CDT::PtLineLocation::OnLine;
        if (CDT::classifyOrientation(orient2d_c99(above.data()), tol) != left ||
            CDT::classifyOrientation(orient2d_c99(below.data()), tol) != right) {
            std::fputs("Orientation tolerance boundary changed\n", stderr);
            return false;
        }
    }
    uint32_t state = 0x1a18ee99u;
    for (unsigned trial = 0; trial < 150000; ++trial) {
        const int exponent = int(draw(state) % 901) - 450;
        const double r = std::ldexp(1.0, exponent);
        const double s = std::ldexp(1.0, exponent - (20 + int(draw(state) % 82)));
        Tri p;
        switch (trial % 6) {
        case 0:
            for (auto &value : p) value = r * (int(draw(state) % 65537) - 32768) / 32768.0;
            break;
        case 1:
            // Exact collinearity with nonzero subtraction tails.
            p = {s, s, 2*r, 2*r, -r, -r};
            break;
        case 2:
            // Low-order perturbation lost in a translated difference.
            p = {s, s + s/8, 2*r, 2*r, -r, -r};
            break;
        case 3:
            p = {r + s, 1.5*r + s, 3*r + s, 2.5*r + s, 5*r + s, 3.5*r + s};
            if ((trial / 6) % 2) p[5] = std::nextafter(p[5], infinity);
            break;
        case 4:
            p = {0, 0, r, 0, s, std::nextafter(tol*r, (trial / 6) % 2 ? infinity : 0.0)};
            break;
        default:
            for (auto &value : p) value = double(int(draw(state) % 17) - 8) * s;
        }
        const unsigned rotation = draw(state) % 3;
        Tri ordered;
        for (unsigned i = 0; i < 3; ++i) {
            const unsigned j = (rotation + ((trial & 1) ? i : 3-i)) % 3;
            ordered[2*i] = p[2*j];
            ordered[2*i+1] = p[2*j+1];
        }
        if (!check_orientation(ordered, trial)) return false;
    }
    for (unsigned i = 0; i < 4; ++i)
        if (!cdt_orient2d_stages[i]) {
            std::fprintf(stderr, "Orientation test missed stage %u\n", i);
            return false;
        }
    std::printf("CDT orientation: 150006 bit-exact inputs, stage exits %lu/%lu/%lu/%lu (includes tolerance checks)\n",
                cdt_orient2d_stages[0], cdt_orient2d_stages[1], cdt_orient2d_stages[2], cdt_orient2d_stages[3]);
    return true;
}
}

int main()
{
    return test_circle() && test_orientation() ? 0 : 1;
}
