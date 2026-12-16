#pragma once

#include "deps.h"

// Reuse the original owning adapter for test and microbenchmark comparisons.
namespace quickhull_oracle {
struct Workspace;
Workspace *create();
void destroy(Workspace *workspace);
deps_status build(deps_rows xyz, Workspace *workspace, deps_output *points, deps_output *triangles);
}
