#pragma once

#include "cdt_workspace.h"
#include "model_obj.h"
#include <cstddef>
#include <memory>

namespace coacd
{
    // One per partition worker. Clip and cap backing are lazy and disjoint.
    // No output refers to either block.
    class ClipScratch
    {
        static constexpr std::size_t Capacity = 2 * 1024 * 1024;
        std::unique_ptr<std::byte[]> buffer;
        deps_cdt_workspace cdt;
        friend bool Clip(const Model &, Model &, Model &, Plane &, ClipScratch &);
    };

    bool Clip(const Model &mesh, Model &pos, Model &neg, Plane &plane, ClipScratch &scratch);

}
