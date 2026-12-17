#pragma once

// Native little-endian diagnostic: magic, then groups of two uint64_t counts
// followed by packed double XYZ target rows and query rows. Keep captures local.
#include "../../src/deps.h"
#include <array>
#include <bit>
#include <cstdint>
#include <cstdio>
#include <cstdlib>

namespace coacd::kd_query_capture {
using Point = std::array<double, 3>;
static_assert(std::endian::native == std::endian::little && sizeof(double) == 8 && sizeof(Point) == 24);
inline constexpr char magic[] = "COACDKD1";
inline constexpr size_t max_bytes = 128u << 20;
inline constexpr size_t max_groups = 4096;
inline constexpr size_t max_rows = 262144;

// Only the serial diagnostic patch enters this scope.
inline bool in_merge = false;
struct MergeScope {
    bool previous = in_merge;
    MergeScope() { in_merge = true; }
    ~MergeScope() { in_merge = previous; }
};

class Capture {
    std::FILE *file = nullptr;
    size_t bytes = 0, groups = 0, ordinal = 0;

    [[noreturn]] static void fail(const char *message)
    {
        std::fprintf(stderr, "merge KD query capture: %s\n", message);
        std::abort();
    }

    void write(const void *data, size_t size)
    {
        if (size > max_bytes - bytes) fail("exceeds 128 MiB");
        if (std::fwrite(data, 1, size, file) != size) fail("cannot write capture");
        bytes += size;
    }

    void write_row(deps_rows rows, size_t i)
    {
        write(static_cast<const unsigned char *>(rows.data) + i * rows.stride, sizeof(Point));
    }

public:
    Capture()
    {
        const char *path = std::getenv("COACD_MERGE_KD_QUERY_CAPTURE");
        if (!path || !*path) return;
        file = std::fopen(path, "wbx");
        if (!file) fail("cannot create capture (path must not exist)");
        write(magic, sizeof(magic) - 1);
    }

    ~Capture()
    {
        if (file && std::fclose(file)) fail("cannot close capture");
    }

    void record(deps_rows target, deps_rows queries)
    {
        if (!file || !target.count || !queries.count) return;
        constexpr size_t stride = 31;
        if (++groups > max_groups || target.count > max_rows || queries.count > max_rows)
            fail("group or row limit exceeded");
        const size_t offset = (ordinal++ * 13) % stride;
        const size_t start = offset < queries.count ? offset : 0;
        const uint64_t counts[2]{target.count, 1 + (queries.count - 1 - start) / stride};
        write(counts, sizeof(counts));
        if (target.stride == sizeof(Point)) write(target.data, target.count * sizeof(Point));
        else for (size_t i = 0; i < target.count; ++i) write_row(target, i);
        for (size_t i = start; i < queries.count; i += stride) write_row(queries, i);
    }
};

inline void record(deps_rows target, deps_rows queries)
{
    if (!in_merge) return;
    static Capture capture;
    capture.record(target, queries);
}
}
