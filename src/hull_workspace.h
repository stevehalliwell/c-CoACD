#pragma once

#include "deps.h"
#include <cstddef>
#include <memory>

namespace coacd
{
    // One per solver worker; reused across hull calls. The kernel only
    // borrows this backing. Only the solver can replace it between calls.
    struct HullScratch
    {
        std::unique_ptr<unsigned char[]> storage;
        size_t bytes = 0;
    };

    // One per search worker. No allocation until that worker builds a hull.
    class QuickHullWorkspace
    {
        struct Destroy
        {
            void operator()(deps_quickhull_workspace *p) const { deps_quickhull_workspace_destroy(p); }
        };
        std::unique_ptr<deps_quickhull_workspace, Destroy> handle;

    public:
        HullScratch ordered;
        deps_quickhull_workspace *get_or_create();
    };
}
