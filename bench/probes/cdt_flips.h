// Adapted from CDT Triangulation.hpp at
// ec03b309fd18102ab1da069f2edf3b37be5d1fb3. See ../../3rd/cdt/LICENSE.
// SPDX-License-Identifier: MPL-2.0
#ifndef COACD_CDT_FLIPS_H
#define COACD_CDT_FLIPS_H

#include "cdt_edge_table.h"
#include "cdt_predicates.h"
#include "cdt_triangle_rows.h"

typedef struct cdt_flip_candidate {
    unsigned opposite, v2, v3, v4, n1, n2, n3, n4;
} cdt_flip_candidate;

static inline cdt_flip_candidate cdt_flip_info(const unsigned char *rows, unsigned id, unsigned v1)
{
    const cdt_triangle_row t = cdt_triangle_read(rows, id);
    cdt_flip_candidate c = {0, 0, 0, 0, 0, 0, 0, 0};
    if (t.vertices[0] == v1) {
        c.opposite = t.neighbors[1];
        c.v2 = t.vertices[1]; c.v4 = t.vertices[2];
        c.n1 = t.neighbors[0]; c.n3 = t.neighbors[2];
    } else if (t.vertices[1] == v1) {
        c.opposite = t.neighbors[2];
        c.v2 = t.vertices[2]; c.v4 = t.vertices[0];
        c.n1 = t.neighbors[1]; c.n3 = t.neighbors[0];
    } else {
        c.opposite = t.neighbors[0];
        c.v2 = t.vertices[0]; c.v4 = t.vertices[1];
        c.n1 = t.neighbors[2]; c.n3 = t.neighbors[1];
    }
    if (c.opposite != UINT_MAX) {
        const cdt_triangle_row o = cdt_triangle_read(rows, c.opposite);
        if (o.neighbors[0] == id) {
            c.v3 = o.vertices[2]; c.n2 = o.neighbors[1]; c.n4 = o.neighbors[2];
        } else if (o.neighbors[1] == id) {
            c.v3 = o.vertices[0]; c.n2 = o.neighbors[2]; c.n4 = o.neighbors[0];
        } else {
            c.v3 = o.vertices[1]; c.n2 = o.neighbors[0]; c.n4 = o.neighbors[1];
        }
    }
    return c;
}

static inline int cdt_flip_side(cdt_point2 p, cdt_point2 a, cdt_point2 b)
{
    const double orientation = cdt_orient2d(a.x, a.y, b.x, b.y, p.x, p.y);
    return orientation < 0 ? -1 : orientation > 0 ? 1 : 0;
}

static inline int cdt_flip_needed(const unsigned char *points, unsigned i1, unsigned i2, unsigned i3, unsigned i4)
{
    const cdt_point2 v1 = cdt_point_read(points, i1), v2 = cdt_point_read(points, i2);
    const cdt_point2 v3 = cdt_point_read(points, i3), v4 = cdt_point_read(points, i4);
    /* i1 is the inserted real or split vertex. Artificial vertices are
       0..2. Use line-side equality when both diagonals touch them. */
    if (i3 < 3) {
        if (i2 < 3) return cdt_flip_side(v2, v1, v4) == cdt_flip_side(v3, v1, v4);
        if (i4 < 3) return cdt_flip_side(v4, v2, v1) == cdt_flip_side(v3, v2, v1);
        return 0;
    }
    if (i2 < 3) return cdt_flip_side(v2, v3, v4) == cdt_flip_side(v1, v3, v4);
    if (i4 < 3) return cdt_flip_side(v4, v2, v3) == cdt_flip_side(v1, v2, v3);
    // CDT's isInCircumcircle takes the query first. The determinant takes it last.
    return cdt_incircle(v2.x, v2.y, v3.x, v3.y, v4.x, v4.y, v1.x, v1.y) > 0;
}

static inline uint64_t cdt_flip_edge_key(unsigned a, unsigned b)
{
    return a < b ? ((uint64_t)a << 32) | b : ((uint64_t)b << 32) | a;
}

/* Null fixed table during bulk insertion. During repair consult the table
   before the geometric decision. Return zero only on flip-stack shortage. */
static inline int cdt_flip_delaunay(cdt_topology_view mesh, const unsigned char *points,
                                    const cdt_edge_table *fixed, unsigned v1, cdt_flip_stack *todo)
{
    assert(v1 >= 3);
    while (todo->size) {
        const unsigned t = cdt_flip_pop(todo);
        const cdt_flip_candidate c = cdt_flip_info(mesh.triangles, t, v1);
        if (c.opposite == UINT_MAX) continue;
        if (fixed && cdt_edge_find(*fixed, cdt_flip_edge_key(c.v2, c.v4))) continue;
        if (!cdt_flip_needed(points, v1, c.v2, c.v3, c.v4)) continue;

        cdt_triangle_flip(mesh, t, c.opposite, v1, c.v2, c.v3, c.v4, c.n1, c.n2, c.n3, c.n4);
        if (!cdt_flip_push(todo, t) || !cdt_flip_push(todo, c.opposite)) return 0;
    }
    return 1;
}

#endif
