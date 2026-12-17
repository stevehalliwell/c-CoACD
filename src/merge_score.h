#pragma once

#include "deps.h"
#include "scratch_arena.h"

namespace coacd::merge_score {

struct Layout {
    size_t nodes, frames, bytes;
};

// Size one tree at a fundamentally aligned arena cursor. No rows are read.
deps_status measure(size_t triangle_count, Layout &out);

// Borrow valid, finite solver-space mesh and XYZ rows. Layouts must come from
// measure() for the respective meshes. Reserve max(la.bytes, lb.bytes) before
// the call. The score is the max of the two directed sampled distances.
// Rewind after each direction, including on shortage; publish only on success.
deps_status distance(deps_mesh_view a, deps_rows sa, const Layout &la,
                     deps_mesh_view b, deps_rows sb, const Layout &lb,
                     scratch_arena &arena, double *score);

} // namespace coacd::merge_score
