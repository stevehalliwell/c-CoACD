#pragma once

#include "quickhull/QuickHull.hpp"

// One per search worker. Only the caller's output owns emitted hull geometry.
// Keep existing embedded vendor storage until the separate type cleanup.
struct deps_quickhull_workspace
{
    quickhull::QuickHull<float> hull;
    std::vector<quickhull::Vector3<float>> points;
    std::vector<std::size_t> remap, face_stack;
    std::vector<bool> face_seen;
};

namespace coacd
{
    using QuickHullWorkspace = deps_quickhull_workspace;
}
