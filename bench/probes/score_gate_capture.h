#pragma once

// Serial diagnostic only. Native Windows/Linux x86-64 format per call:
// two uint64_t row counts, double gate result, then A and B packed double XYZ.
// Raw mesh coordinates stay local. Never time a capture build.
#include "src/deps_buffers.h"
#include <cstdint>
#include <cstdio>
#include <cstdlib>

namespace coacd::gate_capture
{
    struct Capture {
        std::FILE *file = nullptr;
        size_t bytes = 0;

        Capture()
        {
            const char *path = std::getenv("COACD_SCORE_GATE_CAPTURE");
            if (!path || !*path) return;
            file = std::fopen(path, "wbx");
            if (!file) {
                std::perror("COACD_SCORE_GATE_CAPTURE");
                std::abort();
            }
        }

        ~Capture()
        {
            if (file && std::fclose(file)) {
                std::perror("score gate capture close");
                std::abort();
            }
        }
    };

    static void record(deps_rows a, deps_rows b, double distance)
    {
        static_assert(sizeof(double) == 8 && sizeof(uint64_t) == 8);
        static Capture capture;
        if (!capture.file) return;
        constexpr size_t limit = 128 * 1024 * 1024;
        constexpr size_t header_bytes = 2 * sizeof(uint64_t) + sizeof(double);
        constexpr size_t point_bytes = 3 * sizeof(double);
        const size_t remaining = limit - capture.bytes;
        if (remaining < header_bytes || a.count > (remaining - header_bytes) / point_bytes ||
            b.count > (remaining - header_bytes) / point_bytes - a.count) {
            std::fputs("score gate capture exceeds 128 MiB\n", stderr);
            std::abort();
        }
        const uint64_t counts[] = {a.count, b.count};
        const auto write = [&](const void *data, size_t size) {
            if (std::fwrite(data, 1, size, capture.file) != size) {
                std::perror("score gate capture write");
                std::abort();
            }
        };
        write(counts, sizeof(counts));
        write(&distance, sizeof(distance));
        for (deps_rows rows : {a, b}) {
            if (rows.stride == point_bytes && rows.count) write(rows.data, rows.count * point_bytes);
            else for (size_t i = 0; i < rows.count; ++i) write(deps_detail::row<double>(rows, i), point_bytes);
        }
        capture.bytes += header_bytes + (a.count + b.count) * point_bytes;
    }
}
