#pragma once

#include "model_obj.h"
#include <cstddef>
#include <memory>
#include <memory_resource>

namespace coacd
{
    // One per solver worker, allocated on its first clip. No output refers to this storage.
    class ClipScratch
    {
        static constexpr std::size_t Capacity = 2 * 1024 * 1024;
        std::unique_ptr<std::byte[]> buffer;
        friend bool Clip(const Model &, Model &, Model &, Plane &, double &, ClipScratch &);
    };

    bool Clip(const Model &mesh, Model &pos, Model &neg, Plane &plane, double &cut_area, ClipScratch &scratch);

}
