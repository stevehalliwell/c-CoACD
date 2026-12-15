#pragma once

#include "quickhull/QuickHull.hpp"

namespace coacd
{
    // One per search worker. Only the caller's output owns emitted hull geometry.
    struct QuickHullWorkspace
    {
        quickhull::QuickHull<float> hull;
        std::vector<quickhull::Vector3<float>> points;
        std::vector<std::size_t> remap, face_stack;
        std::vector<bool> face_seen;
    };
}
