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

struct cdt_cap_prepared {
    const void *rows; // Opaque view into the unchanged topology scratch.
    size_t triangle_slots, output_rows;
};

// Prepare borrows disjoint input and scratch. Inputs and the flip span are
// no longer needed after success. Keep topology backing live and unmodified
// until emit or discard. Failed prepare leaves prepared and usage untouched.
deps_status cdt_arena_prepare(const deps_xy *xy, size_t point_count,
                             const deps_edge *edges, size_t edge_count,
                             cdt_cap_buffers scratch, cdt_cap_prepared *prepared, cdt_cap_usage *usage);
// Fixed output only. Do not copy or forge prepared state. Failed emit may be
// retried; successful emit consumes the view, leaving the scratch reusable.
deps_status cdt_arena_emit(cdt_cap_prepared *prepared, deps_output *triangles);

// Borrow disjoint scratch, inputs, and fixed output for one cap. Ignore any
// output growth callback. On failure preserve output rows, size, and usage.
deps_status cdt_arena_cap(const deps_xy *xy, size_t point_count,
                         const deps_edge *edges, size_t edge_count,
                         cdt_cap_buffers scratch, cdt_cap_usage *usage, deps_output *triangles);
