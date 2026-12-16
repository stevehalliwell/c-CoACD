#pragma once

#include "deps.h"

struct cdt_cap_buffers {
    unsigned *flips;
    size_t flip_capacity;
    void *arena; // Aligned to std::max_align_t.
    size_t arena_bytes;
};

struct cdt_cap_usage {
    size_t flip_ids, arena_bytes;
};

// Borrow disjoint scratch, inputs, and fixed output for one cap. Ignore any
// output growth callback. On failure preserve output rows, size, and usage.
deps_status cdt_arena_cap(const deps_xy *xy, size_t point_count,
                         const deps_edge *edges, size_t edge_count,
                         cdt_cap_buffers scratch, cdt_cap_usage *usage, deps_output *triangles);
