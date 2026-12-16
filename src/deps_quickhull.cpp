// Own and grow trial-hull storage outside the fixed-capacity C kernel.
#include "deps_buffers.h"
#include "quickhull_arena.h"

#include <cstdint>
#include <memory>

struct deps_quickhull_workspace {
    std::unique_ptr<unsigned char[]> retained;
};

namespace {
constexpr size_t retained_bytes = 1u << 20;

// Grow actual output storage once using the measured hull counts. Never
// reserve input-sized output or write into memory beyond the vector size.
template<class T> void reserve_rows(deps_output &output, size_t count)
{
    constexpr size_t limit = PTRDIFF_MAX / (3 * sizeof(T));
    if (output.size > limit || count > limit - output.size) throw std::bad_alloc{};
    const size_t required = output.size + count;
    if (required <= output.capacity) return;
    auto *rows = output.grow ? output.grow(output.context, required) : nullptr;
    if (!rows) throw std::bad_alloc{};
    output.data = rows;
    output.capacity = required;
}
} // namespace

extern "C" deps_status deps_quickhull_workspace_create(deps_quickhull_workspace **out)
{
    return coacd::deps_detail::status([&] {
        *out = new deps_quickhull_workspace{};
        return DEPS_OK;
    });
}

extern "C" void deps_quickhull_workspace_destroy(deps_quickhull_workspace *workspace)
{
    delete workspace;
}

extern "C" deps_status deps_quickhull(deps_rows xyz, deps_quickhull_workspace *workspace,
                                     deps_output *points, deps_output *triangles)
{
    if (!xyz.count) return DEPS_OK;
    if (!points || !triangles || points == triangles || points->size > points->capacity ||
        triangles->size > triangles->capacity) return DEPS_ERROR;
    return coacd::deps_detail::status([&] {
        deps_quickhull_workspace local;
        auto &retained = workspace ? workspace->retained : local.retained;
        if (!retained) retained.reset(new unsigned char[retained_bytes]);
        void *scratch = retained.get();
        size_t bytes = retained_bytes;
        std::unique_ptr<unsigned char[]> temporary;
        deps_hull_counts counts;
        auto result = quickhull_arena_prepare(xyz, scratch, bytes, &counts, nullptr);
        // Only scratch exhaustion retries. A geometric decline goes to the
        // caller, which retains the existing ordered-hull fallback.
        while (result == DEPS_OUT_OF_MEMORY) {
            if (bytes > size_t(PTRDIFF_MAX) / 2) return DEPS_OUT_OF_MEMORY;
            bytes *= 2;
            temporary.reset();
            temporary.reset(new unsigned char[bytes]);
            scratch = temporary.get();
            result = quickhull_arena_prepare(xyz, scratch, bytes, &counts, nullptr);
        }
        if (result != DEPS_OK) return result;
        reserve_rows<double>(*points, counts.points);
        reserve_rows<int>(*triangles, counts.triangles);
        return quickhull_arena_emit(scratch, points, triangles);
    });
}
