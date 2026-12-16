// Isolated storage candidate. The staged CDT sources retain their original
// MPL-2.0 and predicate notices. Rename the namespace to link the pinned
// oracle in the same executable without mixing template instantiations.
#include "cdt_cap_arena.h"
#include "deps_buffers.h"

#define CDT CoacdCdtCapArena
#include "Triangulation.h"
#undef CDT

#include <type_traits>

static_assert(std::is_same_v<CoacdCdtCapArena::TriInd, unsigned>);

deps_status cdt_arena_cap(const deps_xy *xy, size_t point_count,
                         const deps_edge *edges, size_t edge_count,
                         cdt_cap_buffers scratch, cdt_cap_usage *usage, deps_output *triangles)
{
    using namespace coacd::deps_detail;
    namespace cdt = CoacdCdtCapArena;
    return status([&] {
        if (point_count < 3) return DEPS_NO_RESULT;
        if ((scratch.flip_capacity && !scratch.flips) || (scratch.arena_bytes && !scratch.arena) ||
            scratch.flip_capacity > PTRDIFF_MAX/sizeof(unsigned) || scratch.arena_bytes > PTRDIFF_MAX ||
            reinterpret_cast<uintptr_t>(scratch.flips) % alignof(unsigned) ||
            reinterpret_cast<uintptr_t>(scratch.arena) % alignof(std::max_align_t)) return DEPS_ERROR;
        cdt_flip_stack work{scratch.flips, scratch.flip_capacity, 0, 0};
        cdt_cap_scratch arena{static_cast<unsigned char *>(scratch.arena), scratch.arena_bytes, 0, 0};
        cdt::Triangulation<double> hull(cdt::detail::defaults::vertexInsertionOrder,
                                        cdt::IntersectingConstraintEdges::TryResolve, 5e-17);
        hull.setCapScratch(work, arena);
        try {
            hull.insertVertices(xy, xy + point_count, [](const deps_xy &p) { return p.x; },
                                                      [](const deps_xy &p) { return p.y; });
            if (hull.capStatus() != DEPS_OK) return hull.capStatus();
            if (edge_count) {
                // Reserve the input count once; split edges can still grow it.
                hull.fixedEdges.reserve(edge_count);
                hull.insertEdges(edges, edges + edge_count, [](const deps_edge &e) { return e.first - 1; },
                                                            [](const deps_edge &e) { return e.second - 1; });
                if (hull.capStatus() != DEPS_OK) return hull.capStatus();
            }
        } catch (const std::runtime_error &) {
            return DEPS_NO_RESULT;
        }
        for (const auto &triangle : hull.triangles) {
            if (cdt::touchesSuperTriangle(triangle)) continue;
            const auto &v = triangle.vertices;
            append(*triangles, std::array{int(v[0] - cdt::nSuperTriangleVertices) + 1,
                                           int(v[1] - cdt::nSuperTriangleVertices) + 1,
                                           int(v[2] - cdt::nSuperTriangleVertices) + 1});
        }
        if (usage) *usage = {work.peak, arena.peak};
        return DEPS_OK;
    });
}
