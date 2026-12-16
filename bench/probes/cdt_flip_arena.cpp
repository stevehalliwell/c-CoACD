// Isolated storage candidate. The staged CDT sources retain their original
// MPL-2.0 and predicate notices. Rename the namespace to link the pinned
// oracle in the same executable without mixing template instantiations.
#include "deps_buffers.h"

#define CDT CoacdCdtFlipArena
#include "Triangulation.h"
#undef CDT

#include <type_traits>

static_assert(std::is_same_v<CoacdCdtFlipArena::TriInd, unsigned>);

deps_status cdt_flip_arena_cap(const deps_xy *xy, size_t point_count,
                              const deps_edge *edges, size_t edge_count,
                              unsigned *scratch, size_t capacity, size_t *peak, deps_output *triangles)
{
    using namespace coacd::deps_detail;
    namespace cdt = CoacdCdtFlipArena;
    return status([&] {
        if (point_count < 3) return DEPS_NO_RESULT;
        if (capacity && !scratch) return DEPS_ERROR;
        cdt_flip_stack work{scratch, capacity, 0, 0};
        cdt::Triangulation<double> hull(cdt::detail::defaults::vertexInsertionOrder,
                                        cdt::IntersectingConstraintEdges::TryResolve, 5e-17);
        hull.setFlipScratch(work);
        try {
            hull.insertVertices(xy, xy + point_count, [](const deps_xy &p) { return p.x; },
                                                      [](const deps_xy &p) { return p.y; });
            if (edge_count)
                hull.insertEdges(edges, edges + edge_count, [](const deps_edge &e) { return e.first - 1; },
                                                            [](const deps_edge &e) { return e.second - 1; });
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
        if (peak) *peak = work.peak;
        return DEPS_OK;
    });
}
