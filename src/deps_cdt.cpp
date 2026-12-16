#include "deps_buffers.h"
#include "Triangulation.h"
#ifdef COACD_CAPTURE_CDT_CAPS
#include "bench/probes/cdt_cap_capture.h"
#endif

extern "C" deps_status deps_cdt_cap(const deps_xy *xy, size_t point_count,
                                    const deps_edge *edges, size_t edge_count, deps_output *triangles)
{
    using namespace coacd::deps_detail;
#ifdef COACD_CAPTURE_CDT_CAPS
    const size_t prefix = triangles->size;
#endif
    const auto result = status([&] {
        if (point_count < 3) return DEPS_NO_RESULT;
        // 5e-17 is 10x the threshold seen to prevent a near-coincident constraint error:
        // https://gist.github.com/cstegel/d8dbadadb45567d61fcfa4bfa78c9150
        CDT::Triangulation<double> cdt(CDT::detail::defaults::vertexInsertionOrder,
                                      CDT::IntersectingConstraintEdges::TryResolve, 5e-17);
        try
        {
            cdt.insertVertices(xy, xy + point_count, [](const deps_xy &p) { return p.x; },
                                                     [](const deps_xy &p) { return p.y; });
            if (edge_count != 0)
                cdt.insertEdges(edges, edges + edge_count,
                                [](const deps_edge &e) { return e.first - 1; },
                                [](const deps_edge &e) { return e.second - 1; });
        }
        catch (const std::runtime_error &)
        {
            return DEPS_NO_RESULT;
        }

        for (const auto &triangle : cdt.triangles)
        {
            if (CDT::touchesSuperTriangle(triangle)) continue;
            const auto &v = triangle.vertices;
            append(*triangles, std::array{int(v[0] - CDT::nSuperTriangleVertices) + 1,
                                           int(v[1] - CDT::nSuperTriangleVertices) + 1,
                                           int(v[2] - CDT::nSuperTriangleVertices) + 1});
        }
        return DEPS_OK;
    });
#ifdef COACD_CAPTURE_CDT_CAPS
    coacd::cdt_capture::record(xy, point_count, edges, edge_count, *triangles, prefix, result);
#endif
    return result;
}
