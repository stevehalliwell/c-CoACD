#include "deps_buffers.h"
#include "btConvexHull/btConvexHullComputer.h"

extern "C" deps_status deps_bullet_hull(deps_rows xyz, deps_output *points, deps_output *triangles)
{
    using namespace coacd::deps_detail;
    return status([&] {
        btConvexHullComputer hull;
        hull.compute(xyz);
        for (int32_t i = 0; i < hull.vertices.size(); ++i)
        {
            const auto &v = hull.vertices[i];
            append(*points, std::array<double, 3>{v.getX(), v.getY(), v.getZ()});
        }
        for (int32_t i = 0; i < hull.faces.size(); ++i)
        {
            const auto *start = &hull.edges[hull.faces[i]];
            const int a = start->getSourceVertex();
            int b = start->getTargetVertex();
            const auto *edge = start->getNextEdgeOfFace();
            int c = edge->getTargetVertex();
            while (c != a)
            {
                append(*triangles, std::array{a, b, c});
                edge = edge->getNextEdgeOfFace();
                b = c;
                c = edge->getTargetVertex();
            }
        }
        return DEPS_OK;
    });
}
