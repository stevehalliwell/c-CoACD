#pragma once

// Native little-endian diagnostic format: magic, then records with four
// uint32_t fields followed by ordered XY, edges, and emitted int triples.
// Capture contains source-derived geometry. Keep it local; do not time it.
#include "src/deps.h"

#include <bit>
#include <cstdint>
#include <cstdio>
#include <cstdlib>
#include <limits>

namespace coacd::cdt_capture {
constexpr char magic[8] = {'C', 'O', 'A', 'C', 'D', 'C', 'T', '1'};
constexpr size_t limit = 512u << 20;
constexpr size_t triangle_bytes = 3 * sizeof(int);
static_assert(std::endian::native == std::endian::little && sizeof(int) == 4 &&
              sizeof(deps_xy) == 16 && sizeof(deps_edge) == 8 &&
              std::numeric_limits<double>::is_iec559);

struct Header {
    uint32_t points, edges, triangles, status;
};
static_assert(sizeof(Header) == 16);

inline void record(const deps_xy *points, size_t point_count, const deps_edge *edges, size_t edge_count,
                   const deps_output &out, size_t prefix, deps_status status)
{
    struct Capture {
        std::FILE *file = nullptr;
        size_t bytes = 0;

        void write(const void *data, size_t size)
        {
            if (size && std::fwrite(data, 1, size, file) != size) {
                std::perror("CDT cap capture write");
                std::abort();
            }
            bytes += size;
        }

        Capture()
        {
            const char *path = std::getenv("COACD_CDT_CAP_CAPTURE");
            if (!path || !*path) return;
            file = std::fopen(path, "wbx");
            if (!file) {
                std::perror("COACD_CDT_CAP_CAPTURE");
                std::abort();
            }
            write(magic, sizeof magic);
        }
        ~Capture()
        {
            if (file && std::fclose(file)) {
                std::perror("CDT cap capture close");
                std::abort();
            }
        }
    };
    static Capture capture;
    if (!capture.file) return;
    const size_t triangles = out.size - prefix;
    size_t remaining = limit - capture.bytes;
    const auto fits = [&remaining](size_t count, size_t width) {
        if (count > remaining / width) return false;
        remaining -= count * width;
        return true;
    };
    if (!fits(1, sizeof(Header)) || !fits(point_count, sizeof(deps_xy)) ||
        !fits(edge_count, sizeof(deps_edge)) || !fits(triangles, triangle_bytes)) {
        std::fputs("CDT cap capture exceeds 512 MiB\n", stderr);
        std::abort();
    }
    const Header header{uint32_t(point_count), uint32_t(edge_count), uint32_t(triangles), uint32_t(status)};
    capture.write(&header, sizeof header);
    capture.write(points, point_count * sizeof(deps_xy));
    capture.write(edges, edge_count * sizeof(deps_edge));
    if (triangles) capture.write(static_cast<const unsigned char *>(out.data) + prefix * triangle_bytes,
                                 triangles * triangle_bytes);
}
}
