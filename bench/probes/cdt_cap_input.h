#pragma once

#include "cdt_cap_capture.h"

#include <array>
#include <cmath>
#include <type_traits>
#include <vector>

namespace coacd::cdt_capture {
using Triangle = std::array<int, 3>;

struct Cap {
    std::vector<deps_xy> points;
    std::vector<deps_edge> edges;
    std::vector<Triangle> expected;
    deps_status status = DEPS_OK;
};

// Borrow one record at a time. Visitor can consume its arrays by move.
template<class Visit> bool read_capture(std::FILE *file, Visit visit)
{
    if (std::fseek(file, 0, SEEK_END)) return false;
    const long length = std::ftell(file);
    if (length < long(sizeof(magic)) || length > long(limit) || std::fseek(file, 0, SEEK_SET)) return false;
    size_t left = static_cast<size_t>(length);
    auto read = [&](void *data, size_t width, size_t count) {
        if (count > left / width || (count && std::fread(data, width, count, file) != count)) return false;
        left -= count * width;
        return true;
    };
    char actual_magic[sizeof magic];
    if (!read(actual_magic, 1, sizeof actual_magic) || std::memcmp(actual_magic, magic, sizeof magic)) return false;

    auto read_rows = [&](auto &rows, size_t count) {
        const size_t width = sizeof(typename std::remove_reference_t<decltype(rows)>::value_type);
        if (count > left / width) return false;
        rows.resize(count);
        return read(rows.data(), width, count);
    };
    const bool nonempty = left != 0;
    Cap cap;
    while (left) {
        Header header;
        if (!read(&header, sizeof header, 1) || (header.status != DEPS_OK && header.status != DEPS_NO_RESULT) ||
            (header.status == DEPS_NO_RESULT && header.triangles)) return false;
        if (!read_rows(cap.points, header.points) || !read_rows(cap.edges, header.edges) ||
            !read_rows(cap.expected, header.triangles)) return false;
        for (const auto &p : cap.points) if (!std::isfinite(p.x) || !std::isfinite(p.y)) return false;
        for (const auto &edge : cap.edges)
            if (edge.first < 1 || uint32_t(edge.first) > header.points ||
                edge.second < 1 || uint32_t(edge.second) > header.points) return false;
        cap.status = static_cast<deps_status>(header.status);
        if (!visit(cap)) return false;
    }
    return nonempty;
}
}
