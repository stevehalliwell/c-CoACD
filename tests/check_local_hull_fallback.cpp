// Link in place of the QuickHull adapter to force the real Model fallback.
#include "deps.h"
#include "hull_workspace.h"
#include "model_obj.h"

#include <cstring>

struct deps_quickhull_workspace { unsigned attempts = 0; };

extern "C" deps_status deps_quickhull_workspace_create(deps_quickhull_workspace **out)
{
    *out = new deps_quickhull_workspace;
    return DEPS_OK;
}

extern "C" void deps_quickhull_workspace_destroy(deps_quickhull_workspace *workspace) { delete workspace; }

extern "C" deps_status deps_quickhull(deps_rows, deps_quickhull_workspace *workspace, deps_output *, deps_output *)
{
    ++workspace->attempts;
    return DEPS_NO_RESULT;
}

int main()
{
    coacd::Model input, direct, fallback;
    input.points = {{0,0,0}, {1,0,0}, {0,1,0}, {0,0,1}};
    coacd::QuickHullWorkspace workspace;
    input.ComputeVCH(direct, workspace.ordered);
    auto *const storage = workspace.ordered.storage.get();
    if (!storage || direct.points.size() != 4 || direct.triangles.size() != 4) return 1;
    for (unsigned run = 1; run <= 2; ++run) {
        input.ComputeCH(fallback, workspace);
        if (workspace.get_or_create()->attempts != run || storage != workspace.ordered.storage.get() ||
            fallback.points.size() != direct.points.size() || fallback.triangles != direct.triangles ||
            std::memcmp(fallback.points.data(), direct.points.data(), direct.points.size() * sizeof(coacd::vec3d))) return 1;
    }
    // A large input with one distinct point takes the transient slab path.
    // It must not evict the ordinary backing used by the worker.
    input.points.assign(9000, {1, 2, 3});
    input.ComputeCH(fallback, workspace);
    if (fallback.points.size() != 1 || fallback.points.front() != coacd::vec3d{1, 2, 3} ||
        !fallback.triangles.empty() || storage != workspace.ordered.storage.get()) return 1;
    input.Clear();
    input.ComputeCH(fallback, workspace);
    return !(fallback.points.empty() && fallback.triangles.empty() && storage == workspace.ordered.storage.get());
}
