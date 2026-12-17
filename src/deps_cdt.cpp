#include "cdt/cdt_cap_arena.h"
#include "cdt_workspace.h"
#include "deps_buffers.h"

#include <array>
#include <memory>

namespace {
constexpr size_t retained_bytes = 256u << 10;
// A grow callback can reenter with the same workspace. The nested cap
// must not overwrite borrowed topology.
struct Lease {
    deps_cdt_workspace *owner;
    explicit Lease(deps_cdt_workspace *workspace)
        : owner(workspace && !workspace->busy ? workspace : nullptr)
    {
        if (owner) owner->busy = true;
    }
    ~Lease() { if (owner) owner->busy = false; }
};
}

extern "C" deps_status deps_cdt_cap_with_workspace(const deps_xy *xy, size_t point_count,
                                                   const deps_edge *edges, size_t edge_count,
                                                   deps_cdt_workspace *workspace, deps_output *triangles)
{
    if (point_count < 3) return DEPS_NO_RESULT;
    constexpr size_t output_limit = PTRDIFF_MAX / (3 * sizeof(int));
    if (!triangles || triangles->size > triangles->capacity || triangles->capacity > output_limit ||
        (triangles->capacity && !triangles->data)) return DEPS_ERROR;
    return coacd::deps_detail::status([&] {
        Lease lease(workspace);
        std::unique_ptr<unsigned char[]> local;
        auto &first = lease.owner ? lease.owner->retained : local;
        if (!first) first = std::make_unique_for_overwrite<unsigned char[]>(retained_bytes);
        std::array<unsigned, 256> initial_flips;
        cdt_cap_buffers scratch{initial_flips.data(), initial_flips.size(), first.get(), retained_bytes};
        cdt_cap_prepared prepared;
        auto result = cdt_arena_prepare(xy, point_count, edges, edge_count, scratch, &prepared, nullptr);
        // Scratch failure publishes nothing, so neither prior span is borrowed
        // during growth. Preserve the small retained slab even on large caps.
        std::unique_ptr<unsigned char[]> extra_arena;
        std::unique_ptr<unsigned[]> extra_flips;
        while (result == DEPS_OUT_OF_MEMORY) {
            if (scratch.arena_bytes > size_t(PTRDIFF_MAX)/2 ||
                scratch.flip_capacity > size_t(PTRDIFF_MAX)/(2*sizeof(unsigned))) return DEPS_OUT_OF_MEMORY;
            scratch.arena_bytes *= 2;
            scratch.flip_capacity *= 2;
            local.reset();
            extra_arena.reset();
            extra_flips.reset();
            extra_arena = std::make_unique_for_overwrite<unsigned char[]>(scratch.arena_bytes);
            extra_flips = std::make_unique_for_overwrite<unsigned[]>(scratch.flip_capacity);
            scratch.arena = extra_arena.get();
            scratch.flips = extra_flips.get();
            result = cdt_arena_prepare(xy, point_count, edges, edge_count, scratch, &prepared, nullptr);
        }
        if (result != DEPS_OK) return result;
        auto out = *triangles;
        if (prepared.output_rows > output_limit - out.size) return DEPS_OUT_OF_MEMORY;
        const size_t need = out.size + prepared.output_rows;
        if (need > out.capacity) {
            out.data = out.grow ? out.grow(out.context, need) : nullptr;
            if (!out.data) return DEPS_OUT_OF_MEMORY;
            out.capacity = need;
        }
        result = cdt_arena_emit(&prepared, &out);
        if (result == DEPS_OK) *triangles = out;
        return result;
    });
}

extern "C" deps_status deps_cdt_cap(const deps_xy *xy, size_t point_count,
                                    const deps_edge *edges, size_t edge_count, deps_output *triangles)
{
    return deps_cdt_cap_with_workspace(xy, point_count, edges, edge_count, nullptr, triangles);
}
