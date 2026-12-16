// Clean batch timing. Do not link the allocation-interposed replay object.
#include "cdt_cap_arena.h"
#include "cdt_cap_input.h"

#include <algorithm>
#include <chrono>
#include <cstddef>
#include <memory>
#include <utility>

// Optional second arena: rename reference entry points for same-process timing.
// Historical staged kernels also need a distinct namespace and C++ linkage.
#ifdef COACD_CDT_REFERENCE_ARENA
#ifndef COACD_CDT_REFERENCE_ARENA_CXX
extern "C"
#endif
deps_status cdt_reference_cap(const deps_xy *, size_t, const deps_edge *, size_t,
                              cdt_cap_buffers, cdt_cap_usage *, deps_output *);
#endif

namespace {
using coacd::cdt_capture::Cap;
using coacd::cdt_capture::Triangle;
using Clock = std::chrono::steady_clock;

struct Batch {
    static constexpr int rounds = 6;
    static constexpr size_t arena_bytes = 4u << 20;
    std::array<unsigned, 4096> flips{};
    std::vector<std::max_align_t> arena = std::vector<std::max_align_t>(arena_bytes / sizeof(std::max_align_t));
    std::vector<Cap> caps;
    std::vector<Triangle> output;

    template<bool use_arena, bool verify> bool run()
    {
        const cdt_cap_buffers scratch{flips.data(), flips.size(), arena.data(), arena.size()*sizeof(arena[0])};
        for (const Cap &cap : caps) {
            deps_output out{output.data(), 0, output.size(), nullptr, nullptr};
            const deps_status status = [&] {
                if constexpr (use_arena)
                    return cdt_arena_cap(cap.points.data(), cap.points.size(), cap.edges.data(), cap.edges.size(),
                                         scratch, nullptr, &out);
                else {
#ifdef COACD_CDT_REFERENCE_ARENA
                    return cdt_reference_cap(cap.points.data(), cap.points.size(), cap.edges.data(), cap.edges.size(),
                                             scratch, nullptr, &out);
#else
                    return deps_cdt_cap(cap.points.data(), cap.points.size(), cap.edges.data(), cap.edges.size(), &out);
#endif
                }
            }();
            if (status != cap.status || out.size != cap.expected.size()) return false;
            if constexpr (verify)
                if (!std::equal(cap.expected.begin(), cap.expected.end(), output.begin())) return false;
        }
        return true;
    }

    bool measure(int file)
    {
        size_t max_rows = 0;
        for (const Cap &cap : caps) max_rows = std::max(max_rows, cap.expected.size());
        output.resize(max_rows);
        if (!run<false, true>() || !run<true, true>()) return false;
        for (int round = 0; round < rounds; ++round) {
            for (int slot = 0; slot < 4; ++slot) {
                const bool use_arena = (slot == 1 || slot == 2) != bool(round % 2);
                const auto begin = Clock::now();
                const bool ok = use_arena ? run<true, false>() : run<false, false>();
                const auto end = Clock::now();
                if (!ok) return false;
                const auto ns = std::chrono::duration_cast<std::chrono::nanoseconds>(end - begin).count();
#ifdef COACD_CDT_REFERENCE_ARENA
                constexpr auto reference = "reference-arena";
#else
                constexpr auto reference = "pinned";
#endif
                std::printf("%d\t%d\t%d\t%s\t%zu\t%lld\n", file, round+1, slot+1,
                            use_arena ? "arena" : reference, caps.size(), static_cast<long long>(ns));
            }
        }
        // Rerun exactness after the interleaved passes, also outside timing.
        return run<true, true>() && run<false, true>();
    }
};
}

int main(int argc, char **argv)
{
    if (argc == 2 && std::strcmp(argv[1], "--help") == 0) {
        std::puts("Usage: cdt-cap-timing CAPTURE.bin [CAPTURE.bin ...]\n"
                  "Write clean cap-batch wall times as TSV. Use captures from the same platform and CPU target.");
        return 0;
    }
    if (argc < 2) {
        std::fputs("cdt-cap-timing: provide at least one capture (see --help)\n", stderr);
        return 2;
    }
    std::puts("file\tround\tslot\tbackend\tcaps\twall_ns");
    for (int i = 1; i < argc; ++i) {
        std::unique_ptr<std::FILE, decltype(&std::fclose)> file(std::fopen(argv[i], "rb"), std::fclose);
        Batch batch;
        if (!file || !coacd::cdt_capture::read_capture(file.get(), [&](Cap &cap) {
                batch.caps.push_back(std::move(cap));
                return true;
            })) {
            std::fprintf(stderr, "CDT capture %d: cannot read a complete capture\n", i);
            return 1;
        }
        file.reset();
        if (!batch.measure(i)) {
            std::fprintf(stderr, "CDT capture %d: replay failed exact output or status check\n", i);
            return 1;
        }
    }
}
