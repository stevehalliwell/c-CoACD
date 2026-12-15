#include "deps_buffers.h"
#include "hull_workspace.h"

extern "C" deps_status deps_quickhull(deps_rows xyz, deps_quickhull_workspace *workspace,
                                       deps_output *points, deps_output *triangles)
{
    using namespace coacd::deps_detail;
    return status([&] {
        if (!workspace)
        {
            deps_quickhull_workspace local;
            return deps_quickhull(xyz, &local, points, triangles);
        }
        auto &scratch = *workspace;
        scratch.points.clear();
        scratch.points.reserve(xyz.count);
        for (size_t i = 0; i < xyz.count; ++i)
        {
            const double *p = row<double>(xyz, i);
            scratch.points.emplace_back(p[0], p[1], p[2]);
        }

        const size_t first = points->size;
        scratch.remap.assign(xyz.count, 0);
        const bool ok = scratch.hull.emitHullFaces(scratch.points, scratch.face_seen, scratch.face_stack, [&](auto face) {
            for (auto &index : face)
            {
                auto &mapped = scratch.remap[index];
                if (!mapped)
                {
                    const auto &p = scratch.points[index];
                    append(*points, std::array<double, 3>{p.x, p.y, p.z});
                    mapped = points->size - first;
                }
                index = mapped - 1;
            }
            append(*triangles, std::array{int(face[1]), int(face[2]), int(face[0])});
        });
        return ok ? DEPS_OK : DEPS_NO_RESULT;
    });
}
