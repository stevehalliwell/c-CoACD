// Adapted from CDT Triangulation.hpp at
// ec03b309fd18102ab1da069f2edf3b37be5d1fb3. See ../../3rd/cdt/LICENSE.
// SPDX-License-Identifier: MPL-2.0
#ifndef COACD_CDT_CAVITY_DISCOVERY_H
#define COACD_CDT_CAVITY_DISCOVERY_H

#include "cdt_constraint_fan.h"
#include "cdt_edge_table.h"
#include "cdt_segment.h"
#include "deps.h"

struct cdt_cavity_id_alignment { char pad; unsigned id; };

typedef struct cdt_cavity_ids {
    unsigned *items;
    size_t count, capacity;
} cdt_cavity_ids;

typedef struct cdt_cavity_path {
    cdt_cap_scratch *arena;
    cdt_cavity_ids triangles, left, right;
    cdt_edge_table outer;
} cdt_cavity_path;

typedef struct cdt_cavity_exit {
    unsigned end, before, after; /* after == UINT_MAX if no fixed edge was crossed */
    cdt_edge_pair edge;
    cdt_point2 point;
} cdt_cavity_exit;

static inline int cdt_cavity_reserve_ids(cdt_cap_scratch *arena, cdt_cavity_ids *ids, size_t capacity)
{
    if (ids->capacity >= capacity) return 1;
    unsigned *next = (unsigned *)cdt_cap_take(arena, capacity, sizeof(*next),
                                               offsetof(struct cdt_cavity_id_alignment, id));
    if (!next) return 0;
    if (ids->count) memcpy(next, ids->items, ids->count * sizeof(*next));
    ids->items = next;
    ids->capacity = capacity;
    return 1;
}

static inline int cdt_cavity_append_id(cdt_cap_scratch *arena, cdt_cavity_ids *ids, unsigned id)
{
    if (ids->count == ids->capacity) {
        const size_t limit = PTRDIFF_MAX / sizeof(id);
        if (ids->count == limit) return 0;
        const size_t left = limit - ids->count;
        const size_t growth = ids->count ? ids->count : 1;
        if (!cdt_cavity_reserve_ids(arena, ids, ids->count + (growth < left ? growth : left))) return 0;
    }
    memcpy(ids->items + ids->count, &id, sizeof(id));
    ++ids->count;
    return 1;
}

static inline int cdt_cavity_seed_ids(cdt_cap_scratch *arena, cdt_cavity_ids *ids, unsigned start, unsigned tip)
{
    assert(ids->count == 0);
    if (!cdt_cavity_reserve_ids(arena, ids, 2)) return 0;
    const unsigned seed[] = {start, tip};
    memcpy(ids->items, seed, sizeof(seed));
    ids->count = 2;
    return 1;
}

static inline int cdt_cavity_assign_outer(cdt_edge_table *outer, const cdt_triangle_row *row,
                                          unsigned a, unsigned b)
{
    return cdt_edge_assign(outer, cdt_edge_key(a, b), row->neighbors[cdt_triangle_edge_slot(row->vertices, a, b)]);
}

static inline int cdt_cavity_append_outer(cdt_edge_table *outer, const cdt_triangle_row *row,
                                          unsigned a, unsigned b)
{
    uint32_t *slot;
    const unsigned other = row->neighbors[cdt_triangle_edge_slot(row->vertices, a, b)];
    const int inserted = cdt_edge_insert(outer, cdt_edge_key(a, b), other, &slot);
    if (inserted < 0) return 0;
    if (!inserted) *slot = UINT_MAX; /* Hanging boundary seen from both sides. */
    return 1;
}

/* Start from a proper fan hit. Follow a valid triangulation to the input end,
   the first on-line vertex, or the first fixed edge. Topology does not change
   until the caller handles the exit. On shortage only private scratch changes. */
static inline deps_status cdt_cavity_discover(cdt_cavity_path *path, const unsigned char *rows,
                                              const unsigned char *points, const cdt_edge_table *fixed,
                                              cdt_edge_pair edge, cdt_fan_hit hit,
                                              cdt_point2 a, cdt_point2 b, double tolerance,
                                              cdt_cavity_exit *out)
{
    cdt_cap_scratch *arena = path->arena;
    cdt_cavity_ids *triangles = &path->triangles, *left = &path->left, *right = &path->right;
    cdt_edge_table *outer = &path->outer;
    const unsigned start = edge.v1;
    unsigned end = edge.v2, triangle = hit.triangle, vl = hit.left, vr = hit.right, pivot = start;
    cdt_triangle_row row = cdt_triangle_read(rows, triangle);
    triangles->count = left->count = right->count = 0;
    if (!cdt_cavity_append_id(arena, triangles, triangle) ||
        !cdt_cavity_seed_ids(arena, left, start, vl) || !cdt_cavity_seed_ids(arena, right, start, vr)) return DEPS_OUT_OF_MEMORY;

    cdt_edge_clear(outer);
    if (!cdt_cavity_assign_outer(outer, &row, start, vl) ||
        !cdt_cavity_assign_outer(outer, &row, start, vr)) return DEPS_OUT_OF_MEMORY;

    while (row.vertices[0] != end && row.vertices[1] != end && row.vertices[2] != end) {
        assert(row.vertices[0] == pivot || row.vertices[1] == pivot || row.vertices[2] == pivot);
        const unsigned next = row.neighbors[cdt_triangle_ccw(cdt_triangle_slot(row.vertices, pivot))];
        assert(next != UINT_MAX);
        const cdt_triangle_row opposite = cdt_triangle_read(rows, next);
        assert(opposite.neighbors[0] == triangle || opposite.neighbors[1] == triangle || opposite.neighbors[2] == triangle);
        const unsigned vertex = opposite.vertices[cdt_triangle_cw(cdt_triangle_slot(opposite.neighbors, triangle))];

        const cdt_edge_pair crossed = cdt_edge_pair_make(vl, vr);
        if (cdt_edge_find(*fixed, cdt_edge_pair_key(crossed))) {
            const cdt_point2 point = cdt_segment_intersection(a, b, cdt_point_read(points, vl), cdt_point_read(points, vr));
            const cdt_cavity_exit result = {end, triangle, next, crossed, point};
            *out = result;
            return DEPS_OK;
        }

        const cdt_segment_side side = cdt_segment_classify(a, b, cdt_point_read(points, vertex), tolerance);
        if (side == CDT_SEGMENT_ON_LINE) {
            end = vertex;
        } else {
            unsigned *tip = side == CDT_SEGMENT_LEFT ? &vl : &vr;
            cdt_cavity_ids *chain = side == CDT_SEGMENT_LEFT ? left : right;
            if (!cdt_cavity_append_outer(outer, &opposite, *tip, vertex) ||
                !cdt_cavity_append_id(arena, chain, vertex)) return DEPS_OUT_OF_MEMORY;
            pivot = *tip;
            *tip = vertex;
        }
        if (!cdt_cavity_append_id(arena, triangles, next)) return DEPS_OUT_OF_MEMORY;
        triangle = next;
        row = opposite;
    }
    if (!cdt_cavity_assign_outer(outer, &row, vl, end) || !cdt_cavity_assign_outer(outer, &row, vr, end) ||
        !cdt_cavity_append_id(arena, left, end) || !cdt_cavity_append_id(arena, right, end)) return DEPS_OUT_OF_MEMORY;

    out->end = end;
    out->after = UINT_MAX;
    return DEPS_OK;
}

#endif
