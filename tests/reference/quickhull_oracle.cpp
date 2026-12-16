#include "quickhull_oracle.h"
#include "deps_buffers.h"
#include "quickhull/QuickHull.hpp"

namespace quickhull_oracle {
struct Workspace
{
    quickhull::QuickHull<float> hull;
    std::vector<quickhull::Vector3<float>> points;
    std::vector<std::size_t> remap, face_stack;
    std::vector<bool> face_seen;
};

Workspace *create() { return new Workspace{}; }
void destroy(Workspace *workspace) { delete workspace; }

deps_status build(deps_rows xyz, Workspace *workspace, deps_output *points, deps_output *triangles)
{
    using namespace coacd::deps_detail;
    return status([&] {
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
} // namespace quickhull_oracle
