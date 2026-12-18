#ifndef COACD_CDT_CAP_ARENA_H
#define COACD_CDT_CAP_ARENA_H

#include <stddef.h>
#include "../deps.h"

/* C99 spelling of the existing max_align_t scratch requirement. */
union cdt_cap_alignment_value { long double floating; long long integer; void *pointer; };
struct cdt_cap_arena_alignment { char pad; union cdt_cap_alignment_value value; };
enum { CDT_CAP_ARENA_ALIGNMENT = offsetof(struct cdt_cap_arena_alignment, value) };

#ifdef __cplusplus
#include <cstddef>
static_assert(CDT_CAP_ARENA_ALIGNMENT == alignof(std::max_align_t));
extern "C" {
#endif

typedef struct cdt_cap_buffers {
    unsigned *flips;
    size_t flip_capacity;
    void *arena; /* Aligned to CDT_CAP_ARENA_ALIGNMENT. */
    size_t arena_bytes;
} cdt_cap_buffers;

typedef struct cdt_cap_usage {
    size_t flip_ids, arena_bytes;
} cdt_cap_usage;

typedef struct cdt_cap_prepared {
    const void *rows; /* Opaque view into the unchanged topology scratch. */
    size_t triangle_slots, output_rows;
} cdt_cap_prepared;

/* Borrow disjoint input and scratch. Inputs and flip span are no longer
   needed after success. Keep topology backing live and unmodified until
   emit or discard. Failed prepare leaves prepared and usage untouched. */
deps_status cdt_arena_prepare(const deps_xy *xy, size_t point_count,
                             const deps_edge *edges, size_t edge_count,
                             cdt_cap_buffers scratch, cdt_cap_prepared *prepared, cdt_cap_usage *usage);

/* Fixed output only. Do not copy or forge prepared state. Failed emit may
   be retried. Successful emit consumes the view, leaving scratch reusable. */
deps_status cdt_arena_emit(cdt_cap_prepared *prepared, deps_output *triangles);

/* Borrow disjoint scratch, inputs, and fixed output for one cap. Ignore any
   output growth callback. On failure preserve output rows, size, and usage. */
deps_status cdt_arena_cap(const deps_xy *xy, size_t point_count,
                         const deps_edge *edges, size_t edge_count,
                         cdt_cap_buffers scratch, cdt_cap_usage *usage, deps_output *triangles);

#ifdef __cplusplus
}
#endif
#endif
