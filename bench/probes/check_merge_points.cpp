// Link separately against reference and candidate static libraries. Compare stdout
// byte-for-byte. stderr counts ordinary operator new only, not Bullet aligned blocks.
#include "process.h"
#include "hull_workspace.h"
#include <bit>
#include <cinttypes>
#include <cstdio>
#include <cstdlib>
#include <new>
#include <random>

static bool counting;
static std::size_t requests, bytes;
void *operator new(std::size_t n) {
    if (void *p = std::malloc(n ? n : 1)) {
        if (counting) { ++requests; bytes += n; }
        return p;
    }
    throw std::bad_alloc();
}
void operator delete(void *p) noexcept { std::free(p); }
void operator delete(void *p, std::size_t) noexcept { std::free(p); }

int main() {
    for (auto mode : {"box", "ch"}) {
        std::mt19937 rng(314159);
        coacd::Params params;
        coacd::HullScratch scratch;
        params.apx_mode = mode;
        requests = bytes = 0;
        for (int trial = 0; trial < 128; ++trial) {
            coacd::Model a, b, out;
            // Empty sides, duplicates, collinear, coplanar and full 3D inputs.
            for (int i = 0; i < trial; ++i) {
                auto coord = [&] { return (int(rng() % 33) - 16) * .125; };
                const double x = coord(), y = coord(), z = coord();
                auto &m = (trial % 7 && i % 2) ? a : b;
                m.points.push_back(trial % 4 == 0 ? coacd::vec3d{1,1,1} :
                                   trial % 4 == 1 ? coacd::vec3d{x,x,x} :
                                   coacd::vec3d{x,y,trial % 4 == 2 ? 0. : z});
                const int k = int(m.points.size()) - 1;
                if (k >= 2) m.triangles.push_back({0,k-1,k});
            }
            counting = true;
            coacd::MergeCH(a, b, out, params, scratch);
            counting = false;
            std::printf("%s %d %zu %zu\n", mode, trial, out.points.size(), out.triangles.size());
            for (const auto &p : out.points) for (double c : p)
                std::printf("%016" PRIx64 "\n", std::bit_cast<std::uint64_t>(c));
            for (const auto &f : out.triangles) std::printf("%d %d %d\n", f[0], f[1], f[2]);
        }
        std::fprintf(stderr, "%s: %zu requests, %zu bytes\n", mode, requests, bytes);
    }
}
