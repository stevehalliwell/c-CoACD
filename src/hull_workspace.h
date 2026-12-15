#pragma once

#include "deps.h"
#include <memory>

namespace coacd
{
    // One per search worker. No allocation until that worker builds a hull.
    class QuickHullWorkspace
    {
        struct Destroy
        {
            void operator()(deps_quickhull_workspace *p) const { deps_quickhull_workspace_destroy(p); }
        };
        std::unique_ptr<deps_quickhull_workspace, Destroy> handle;

    public:
        deps_quickhull_workspace *get_or_create();
    };
}
