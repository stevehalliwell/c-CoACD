#ifndef COACD_CDT_CAP_ROWS_H
#define COACD_CDT_CAP_ROWS_H

#include "cdt_arena_rows.h"
#include "cdt_cap_seed.h"
#include "cdt_edge_table.h"

struct cdt_cap_triangle_alignment { char pad; cdt_triangle_row row; };
struct cdt_cap_point_alignment { char pad; deps_xy row; };
struct cdt_cap_adjacent_alignment { char pad; unsigned row; };
struct cdt_cap_edge_alignment { char pad; cdt_edge_pair row; };

static inline int cdt_cap_reserve_topology(cdt_cap_scratch *arena, cdt_arena_rows *triangles,
                                           cdt_arena_rows *points, cdt_arena_rows *adjacent,
                                           cdt_cap_seed_capacity capacity)
{
    return cdt_rows_reserve(arena, triangles, capacity.triangles, sizeof(cdt_triangle_row),
                           offsetof(struct cdt_cap_triangle_alignment, row)) &&
           cdt_rows_reserve(arena, points, capacity.vertices, sizeof(deps_xy),
                           offsetof(struct cdt_cap_point_alignment, row)) &&
           cdt_rows_reserve(arena, adjacent, capacity.vertices, sizeof(unsigned),
                           offsetof(struct cdt_cap_adjacent_alignment, row));
}

static inline int cdt_cap_append_vertex(cdt_cap_scratch *arena, cdt_arena_rows *points,
                                        cdt_arena_rows *adjacent, deps_xy point)
{
    assert(points->count == adjacent->count);
    const unsigned unattached = UINT_MAX;
    return points->count < INT_MAX &&
           cdt_rows_append(arena, points, &point, sizeof(point), offsetof(struct cdt_cap_point_alignment, row)) &&
           cdt_rows_append(arena, adjacent, &unattached, sizeof(unattached), offsetof(struct cdt_cap_adjacent_alignment, row));
}

/* Return the first of two consecutive IDs, or UINT_MAX on shortage. The
   split overwrites both slots before any read. If the second append grows,
   keep the first row initialized so only initialized bytes are copied. */
static inline unsigned cdt_cap_claim_triangle_pair(cdt_cap_scratch *arena, cdt_arena_rows *triangles)
{
    assert(triangles->count <= triangles->capacity);
    const size_t first = triangles->count;
    if (first <= UINT_MAX - 2u && triangles->capacity - first >= 2) {
        triangles->count = first + 2;
        return (unsigned)first;
    }
    const size_t align = offsetof(struct cdt_cap_triangle_alignment, row);
    const cdt_triangle_row blank = {{UINT_MAX, UINT_MAX, UINT_MAX}, {UINT_MAX, UINT_MAX, UINT_MAX}};
    if (first >= UINT_MAX || !cdt_rows_append(arena, triangles, &blank, sizeof(blank), align) ||
        triangles->count >= UINT_MAX || !cdt_rows_append(arena, triangles, &blank, sizeof(blank), align)) return UINT_MAX;
    return (unsigned)first;
}

static inline int cdt_cap_push_edge(cdt_cap_scratch *arena, cdt_arena_rows *pending, cdt_edge_pair edge)
{
    return cdt_rows_append(arena, pending, &edge, sizeof(edge), offsetof(struct cdt_cap_edge_alignment, row));
}

static inline cdt_edge_pair cdt_cap_pop_edge(cdt_arena_rows *pending)
{
    assert(pending->count);
    return ((const cdt_edge_pair *)pending->items)[--pending->count];
}

#endif
