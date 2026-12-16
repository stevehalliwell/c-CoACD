// Isolated storage candidate. The staged CDT sources retain their original
// MPL-2.0 and predicate notices. Rename the namespace to link the pinned
// oracle in the same executable without mixing template instantiations.
#include "cdt_cap_arena.h"

#define CDT CoacdCdtCapArena
#include "Triangulation.h"
#undef CDT

#include <array>
#include <cmath>
#include <cstring>
#include <limits>
#include <type_traits>

static_assert(std::is_same_v<CoacdCdtCapArena::TriInd, unsigned>);

deps_status cdt_arena_prepare(const deps_xy *xy, size_t point_count,
                             const deps_edge *edges, size_t edge_count,
                             cdt_cap_buffers scratch, cdt_cap_prepared *prepared, cdt_cap_usage *usage)
{
    namespace cdt = CoacdCdtCapArena;
    if (point_count < 3) return DEPS_NO_RESULT;
    if (point_count > (size_t(std::numeric_limits<int>::max()) - 4)/2 ||
        point_count > PTRDIFF_MAX/sizeof(deps_xy) || edge_count > PTRDIFF_MAX/sizeof(deps_edge) ||
        !prepared || !xy || (edge_count && !edges) ||
        (scratch.flip_capacity && !scratch.flips) || (scratch.arena_bytes && !scratch.arena) ||
        scratch.flip_capacity > PTRDIFF_MAX/sizeof(unsigned) || scratch.arena_bytes > PTRDIFF_MAX ||
        reinterpret_cast<uintptr_t>(scratch.flips) % alignof(unsigned) ||
        reinterpret_cast<uintptr_t>(scratch.arena) % alignof(std::max_align_t)) return DEPS_ERROR;
    for (size_t i = 0; i < point_count; ++i)
        if (!std::isfinite(xy[i].x) || !std::isfinite(xy[i].y)) return DEPS_ERROR;
    for (size_t i = 0; i < edge_count; ++i)
        if (edges[i].first < 1 || size_t(edges[i].first) > point_count ||
            edges[i].second < 1 || size_t(edges[i].second) > point_count) return DEPS_ERROR;

    cdt_flip_stack work{scratch.flips, scratch.flip_capacity, 0, 0};
    cdt_cap_scratch arena{static_cast<unsigned char *>(scratch.arena), scratch.arena_bytes, 0, 0};
    cdt::Triangulation<double> hull(cdt::detail::defaults::vertexInsertionOrder,
                                    cdt::IntersectingConstraintEdges::TryResolve, 5e-17);
    hull.setCapScratch(work, arena);
    hull.insertVertices(xy, xy + point_count, [](const deps_xy &p) { return p.x; },
                                              [](const deps_xy &p) { return p.y; });
    if (hull.capStatus() != DEPS_OK) return hull.capStatus();
    if (edge_count) {
        // Reserve the input count once; split edges can still grow it.
        if (!hull.fixedEdges.reserve(edge_count)) return DEPS_OUT_OF_MEMORY;
        hull.insertEdges(edges, edges + edge_count, [](const deps_edge &e) { return e.first - 1; },
                                                    [](const deps_edge &e) { return e.second - 1; });
        if (hull.capStatus() != DEPS_OK) return hull.capStatus();
    }
    size_t count = 0;
    for (const auto &triangle : hull.triangles) count += !cdt::touchesSuperTriangle(triangle);
    *prepared = {hull.triangles.begin(), hull.triangles.size(), count};
    if (usage) *usage = {work.peak, arena.peak};
    return DEPS_OK;
}

deps_status cdt_arena_emit(cdt_cap_prepared *prepared, deps_output *triangles)
{
    namespace cdt = CoacdCdtCapArena;
    using Row = std::array<int, 3>;
    static_assert(sizeof(Row) == 3 * sizeof(int));
    if (!prepared || !prepared->rows || !triangles || triangles->size > triangles->capacity ||
        triangles->capacity > PTRDIFF_MAX/sizeof(Row) || (triangles->capacity && !triangles->data)) return DEPS_ERROR;
    if (prepared->output_rows > triangles->capacity - triangles->size) return DEPS_OUT_OF_MEMORY;
    auto *out = static_cast<unsigned char *>(triangles->data);
    size_t size = triangles->size;
    const auto *rows = static_cast<const cdt::Triangle *>(prepared->rows);
    for (size_t i = 0; i < prepared->triangle_slots; ++i) {
        const auto &triangle = rows[i];
        if (cdt::touchesSuperTriangle(triangle)) continue;
        const auto &v = triangle.vertices;
        const Row row{int(v[0] - cdt::nSuperTriangleVertices) + 1,
                      int(v[1] - cdt::nSuperTriangleVertices) + 1,
                      int(v[2] - cdt::nSuperTriangleVertices) + 1};
        std::memcpy(out + size * sizeof(Row), row.data(), sizeof(Row));
        ++size;
    }
    triangles->size = size;
    *prepared = {};
    return DEPS_OK;
}

deps_status cdt_arena_cap(const deps_xy *xy, size_t point_count,
                         const deps_edge *edges, size_t edge_count,
                         cdt_cap_buffers scratch, cdt_cap_usage *usage, deps_output *triangles)
{
    cdt_cap_prepared prepared;
    cdt_cap_usage used;
    auto status = cdt_arena_prepare(xy, point_count, edges, edge_count, scratch, &prepared, &used);
    if (status != DEPS_OK) return status;
    status = cdt_arena_emit(&prepared, triangles);
    if (status == DEPS_OK && usage) *usage = used;
    return status;
}
