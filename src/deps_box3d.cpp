#include "deps_hull_output.h"

#include <box3d/collision.h>
#include <box3d/constants.h>

#include <cfloat>
#include <climits>
#include <memory>

extern "C" deps_status deps_box3d_hull(deps_rows xyz, deps_output *points, deps_output *triangles)
{
    using namespace coacd::deps_detail;
    return status([&] {
        if (xyz.count < 4) return DEPS_NO_RESULT;
        if (xyz.count > INT_MAX - 4) return DEPS_ERROR; // Builder reserves pointCount + 4 slots.

        std::vector<b3Vec3> packed;
        packed.reserve(xyz.count);
        for (size_t i = 0; i < xyz.count; ++i)
        {
            const auto p = read<double, 3>(xyz, i);
            if (!finite(p) || std::abs(p[0]) > FLT_MAX || std::abs(p[1]) > FLT_MAX || std::abs(p[2]) > FLT_MAX)
                return DEPS_NO_RESULT;
            packed.push_back({static_cast<float>(p[0]), static_cast<float>(p[1]), static_cast<float>(p[2])});
        }
        const std::unique_ptr<b3HullData, decltype(&b3DestroyHull)> hull(
            b3CreateHull(packed.data(), static_cast<int>(packed.size()), B3_MAX_HULL_VERTICES), b3DestroyHull);
        if (!hull) return DEPS_NO_RESULT;

        const auto *vertices = b3GetHullPoints(hull.get());
        const auto *edges = b3GetHullEdges(hull.get());
        const auto *faces = b3GetHullFaces(hull.get());
        for (int i = 0; i < hull->vertexCount; ++i)
        {
            const auto &p = vertices[i];
            const HullPoint out{p.x, p.y, p.z};
            if (!finite(out)) return DEPS_NO_RESULT;
            append(*points, out);
        }
        for (int i = 0; i < hull->faceCount; ++i)
        {
            const int first = faces[i].edge;
            for (int edge = edges[first].next; edges[edge].next != first; edge = edges[edge].next)
                append(*triangles, HullFace{edges[first].origin, edges[edge].origin, edges[edges[edge].next].origin});
        }
        return DEPS_OK;
    });
}
