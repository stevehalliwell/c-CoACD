// Adapted from CDT Triangulation.hpp at
// ec03b309fd18102ab1da069f2edf3b37be5d1fb3. See ../../3rd/cdt/LICENSE.
// SPDX-License-Identifier: MPL-2.0
#ifndef COACD_CDT_TRIANGLE_ROWS_H
#define COACD_CDT_TRIANGLE_ROWS_H

#include <assert.h>
#include <limits.h>
#include <stddef.h>
#include <string.h>
#include "cdt_flip_stack.h"

typedef struct cdt_point2 {
    double x, y;
} cdt_point2;

static inline cdt_point2 cdt_point_read(const unsigned char *points, unsigned id)
{
    cdt_point2 p;
    memcpy(&p, points + id * sizeof(p), sizeof(p));
    return p;
}

typedef struct cdt_triangle_row {
    unsigned vertices[3], neighbors[3];
} cdt_triangle_row;

typedef struct cdt_topology_view {
    unsigned char *triangles;
    unsigned *adjacent;
} cdt_topology_view;

/* C++ passes a byte view of layout-checked rows. Copy instead of aliasing
   the C++ objects as C rows. UINT_MAX marks absent neighbors. */
static inline cdt_triangle_row cdt_triangle_read(const unsigned char *rows, unsigned id)
{
    cdt_triangle_row row;
    memcpy(&row, rows + id * sizeof(row), sizeof(row));
    return row;
}

static inline void cdt_triangle_write(cdt_topology_view mesh, unsigned id, cdt_triangle_row value)
{
    memcpy(mesh.triangles + id * sizeof(value), &value, sizeof(value));
}

static inline unsigned cdt_triangle_ccw(unsigned slot) { return slot == 2 ? 0 : slot + 1; }
static inline unsigned cdt_triangle_cw(unsigned slot) { return slot == 0 ? 2 : slot - 1; }
static inline unsigned cdt_triangle_slot(const unsigned ids[3], unsigned id)
{
    return ids[0] == id ? 0 : ids[1] == id ? 1 : 2;
}

/* Slot of an undirected edge in the triangle's ordered vertex row. */
static inline unsigned cdt_triangle_edge_slot(const unsigned vertices[3], unsigned a, unsigned b)
{
    assert(vertices[0] == a || vertices[1] == a || vertices[2] == a);
    assert(vertices[0] == b || vertices[1] == b || vertices[2] == b);
    assert((vertices[0] != a && vertices[0] != b) || (vertices[1] != a && vertices[1] != b) ||
           (vertices[2] != a && vertices[2] != b));
    if (vertices[0] == a) return vertices[1] == b ? 0 : 2;
    if (vertices[0] == b) return vertices[1] == a ? 0 : 2;
    return 1;
}

static inline void cdt_triangle_set_neighbor(cdt_topology_view mesh, unsigned id, unsigned slot, unsigned next)
{
    assert(id != UINT_MAX && slot < 3);
    unsigned char *base = mesh.triangles + id * sizeof(cdt_triangle_row) + offsetof(cdt_triangle_row, neighbors);
    memcpy(base + slot * sizeof(next), &next, sizeof(next));
}

static inline void cdt_triangle_redirect(cdt_topology_view mesh, unsigned id, unsigned old, unsigned next)
{
    if (id == UINT_MAX) return;
    unsigned char *base = mesh.triangles + id * sizeof(cdt_triangle_row) + offsetof(cdt_triangle_row, neighbors);
    unsigned neighbors[3];
    memcpy(neighbors, base, sizeof(neighbors));
    assert(neighbors[0] == old || neighbors[1] == old || neighbors[2] == old);
    const unsigned slot = cdt_triangle_slot(neighbors, old);
    memcpy(base + slot * sizeof(next), &next, sizeof(next));
}

static inline void cdt_triangle_attach(cdt_topology_view mesh, unsigned v, unsigned t)
{
    assert(t != UINT_MAX);
    mesh.adjacent[v] = t;
#ifndef NDEBUG
    const cdt_triangle_row row = cdt_triangle_read(mesh.triangles, t);
    assert(row.vertices[0] == v || row.vertices[1] == v || row.vertices[2] == v);
#endif
}

static inline void cdt_triangle_flip(cdt_topology_view mesh, unsigned t, unsigned opposite,
                                     unsigned v1, unsigned v2, unsigned v3, unsigned v4,
                                     unsigned n1, unsigned n2, unsigned n3, unsigned n4)
{
    const cdt_triangle_row first = {{v4, v1, v3}, {n3, opposite, n4}};
    const cdt_triangle_row second = {{v2, v3, v1}, {n2, t, n1}};
    cdt_triangle_write(mesh, t, first);
    cdt_triangle_write(mesh, opposite, second);
    cdt_triangle_redirect(mesh, n1, t, opposite);
    cdt_triangle_redirect(mesh, n4, opposite, t);
    cdt_triangle_attach(mesh, v4, t);
    cdt_triangle_attach(mesh, v2, opposite);
}

/* Both new IDs are reserved before this call. Push in CDT order; low
   capacity leaves the same internal partial stack as the reference. */
static inline int cdt_triangle_insert_inside(cdt_topology_view mesh, unsigned v, unsigned t,
                                             unsigned new1, unsigned new2, cdt_flip_stack *todo)
{
    const cdt_triangle_row old = cdt_triangle_read(mesh.triangles, t);
    const unsigned v1 = old.vertices[0], v2 = old.vertices[1], v3 = old.vertices[2];
    const unsigned n1 = old.neighbors[0], n2 = old.neighbors[1], n3 = old.neighbors[2];
    const cdt_triangle_row a = {{v2, v3, v}, {n2, new2, t}};
    const cdt_triangle_row b = {{v3, v1, v}, {n3, t, new1}};
    const cdt_triangle_row c = {{v1, v2, v}, {n1, new1, new2}};
    cdt_triangle_write(mesh, new1, a);
    cdt_triangle_write(mesh, new2, b);
    cdt_triangle_write(mesh, t, c);
    cdt_triangle_attach(mesh, v, t);
    cdt_triangle_attach(mesh, v3, new1);
    cdt_triangle_redirect(mesh, n2, t, new1);
    cdt_triangle_redirect(mesh, n3, t, new2);
    return cdt_flip_push(todo, t) && cdt_flip_push(todo, new1) && cdt_flip_push(todo, new2);
}

static inline unsigned cdt_triangle_opposed_vertex(cdt_triangle_row row, unsigned neighbor)
{
    assert(row.neighbors[0] == neighbor || row.neighbors[1] == neighbor || row.neighbors[2] == neighbor);
    return cdt_triangle_cw(cdt_triangle_slot(row.neighbors, neighbor));
}

static inline int cdt_triangle_insert_on_edge(cdt_topology_view mesh, unsigned v, unsigned t1, unsigned t2,
                                              unsigned new1, unsigned new2, cdt_flip_stack *todo)
{
    const cdt_triangle_row first = cdt_triangle_read(mesh.triangles, t1);
    const cdt_triangle_row second = cdt_triangle_read(mesh.triangles, t2);
    const unsigned i = cdt_triangle_opposed_vertex(first, t2);
    const unsigned j = cdt_triangle_opposed_vertex(second, t1);
    const unsigned v1 = first.vertices[i], v2 = first.vertices[cdt_triangle_ccw(i)];
    const unsigned v3 = second.vertices[j], v4 = second.vertices[cdt_triangle_ccw(j)];
    const unsigned n1 = first.neighbors[i], n4 = first.neighbors[cdt_triangle_cw(i)];
    const unsigned n3 = second.neighbors[j], n2 = second.neighbors[cdt_triangle_cw(j)];
    const cdt_triangle_row a = {{v, v1, v2}, {new1, n1, t2}};
    const cdt_triangle_row b = {{v, v2, v3}, {t1, n2, new2}};
    const cdt_triangle_row c = {{v, v4, v1}, {new2, n4, t1}};
    const cdt_triangle_row d = {{v, v3, v4}, {t2, n3, new1}};
    cdt_triangle_write(mesh, t1, a);
    cdt_triangle_write(mesh, t2, b);
    cdt_triangle_write(mesh, new1, c);
    cdt_triangle_write(mesh, new2, d);
    cdt_triangle_attach(mesh, v, t1);
    cdt_triangle_attach(mesh, v4, new1);
    cdt_triangle_redirect(mesh, n4, t1, new1);
    cdt_triangle_redirect(mesh, n3, t2, new2);
    return cdt_flip_push(todo, t1) && cdt_flip_push(todo, new2) &&
           cdt_flip_push(todo, t2) && cdt_flip_push(todo, new1);
}

#endif
