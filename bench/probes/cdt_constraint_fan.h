// Adapted from CDT Triangulation.hpp at
// ec03b309fd18102ab1da069f2edf3b37be5d1fb3. See ../../3rd/cdt/LICENSE.
// SPDX-License-Identifier: MPL-2.0
#ifndef COACD_CDT_CONSTRAINT_FAN_H
#define COACD_CDT_CONSTRAINT_FAN_H

#include <math.h>
#include "cdt_predicates.h"
#include "cdt_triangle_rows.h"

typedef struct cdt_fan_hit {
    unsigned triangle, left, right;
} cdt_fan_hit;

static inline unsigned cdt_fan_slot(cdt_triangle_row row, unsigned vertex)
{
    assert(row.vertices[0] == vertex || row.vertices[1] == vertex || row.vertices[2] == vertex);
    return cdt_triangle_slot(row.vertices, vertex);
}

/* Real vertices have a closed clockwise fan inside the super-triangle. */
static inline int cdt_fan_has_edge(const unsigned char *rows, unsigned start, unsigned a, unsigned b)
{
    if (a == b) return 0;
    assert(start != UINT_MAX);
    const cdt_triangle_row first = cdt_triangle_read(rows, start);
    const unsigned a_slot = cdt_fan_slot(first, a);
    // A full clockwise walk checks the other edge of this row last.
    // Only existence is needed, so check the whole starting triangle.
    if (first.vertices[0] == b || first.vertices[1] == b || first.vertices[2] == b) return 1;
    unsigned t = first.neighbors[a_slot];
    assert(t != UINT_MAX);
    while (t != start) {
        const cdt_triangle_row row = cdt_triangle_read(rows, t);
        unsigned vertex;
        if (row.vertices[0] == a) {
            t = row.neighbors[0];
            vertex = row.vertices[1];
        } else if (row.vertices[1] == a) {
            t = row.neighbors[1];
            vertex = row.vertices[2];
        } else {
            assert(row.vertices[2] == a);
            t = row.neighbors[2];
            vertex = row.vertices[0];
        }
        assert(t != UINT_MAX);
        if (vertex == b) return 1;
    }
    return 0;
}

static inline double cdt_fan_orientation(cdt_point2 a, cdt_point2 b, const unsigned char *points, unsigned id)
{
    const cdt_point2 p = cdt_point_read(points, id);
    return cdt_orient2d(a.x, a.y, b.x, b.y, p.x, p.y);
}

/* Only call after cdt_fan_has_edge misses. A hit can name a crossed triangle
   or a vertex on the segment (triangle == UINT_MAX and left == right). */
static inline cdt_fan_hit cdt_fan_intersect(const unsigned char *rows, const unsigned char *points,
                                            unsigned start, unsigned a_id, cdt_point2 a, cdt_point2 b,
                                            double tolerance)
{
    unsigned t = start;
    do {
        assert(t != UINT_MAX);
        const cdt_triangle_row row = cdt_triangle_read(rows, t);
        const unsigned slot = cdt_fan_slot(row, a_id);
        const unsigned p2 = row.vertices[cdt_triangle_ccw(slot)];
        const double o2 = cdt_fan_orientation(a, b, points, p2);
        if (o2 < 0) {
            const unsigned p1 = row.vertices[cdt_triangle_cw(slot)];
            const double o1 = cdt_fan_orientation(a, b, points, p1);
            if (o1 > 0) {
                if (tolerance) {
                    const int choose_p1 = fabs(o1) <= fabs(o2);
                    const double closest = choose_p1 ? o1 : o2;
                    if (!(closest < -tolerance) && !(closest > tolerance)) {
                        const unsigned split = choose_p1 ? p1 : p2;
                        const cdt_fan_hit hit = {UINT_MAX, split, split};
                        return hit;
                    }
                }
                const cdt_fan_hit hit = {t, p1, p2};
                return hit;
            }
            if (!(o1 < 0)) {
                const cdt_fan_hit hit = {UINT_MAX, p1, p1};
                return hit;
            }
        }
        t = row.neighbors[slot];
    } while (t != start);

    const cdt_fan_hit no_hit = {UINT_MAX, UINT_MAX, UINT_MAX};
    return no_hit;
}

static inline void cdt_fan_pivot(cdt_topology_view mesh, unsigned v)
{
    assert(mesh.adjacent[v] != UINT_MAX);
    const cdt_triangle_row row = cdt_triangle_read(mesh.triangles, mesh.adjacent[v]);
    cdt_triangle_attach(mesh, v, row.neighbors[cdt_fan_slot(row, v)]);
}

#endif
