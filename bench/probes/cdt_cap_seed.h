// Adapted from CDT Triangulation.h and Triangulation.hpp at
// ec03b309fd18102ab1da069f2edf3b37be5d1fb3. See ../../3rd/cdt/LICENSE.
// SPDX-License-Identifier: MPL-2.0
#ifndef COACD_CDT_CAP_SEED_H
#define COACD_CDT_CAP_SEED_H

#include "cdt_super_triangle.h"
#include "cdt_triangle_rows.h"

typedef struct cdt_cap_seed_capacity {
    size_t triangles, vertices;
} cdt_cap_seed_capacity;

/* The cap caller bounds count before sizing. Keep pinned headroom for
   vertices inserted when resolving constraints. */
static inline cdt_cap_seed_capacity cdt_cap_seed_size(size_t count)
{
    cdt_cap_seed_capacity capacity = {2 * count + 1, count + CDT_SUPER_VERTICES};
    if (count >= 1000) {
        capacity.triangles = (size_t)(capacity.triangles * 1.1);
        capacity.vertices = (size_t)(capacity.vertices * 1.1);
    }
    return capacity;
}

/* All spans are disjoint and reserved before initialization. Borrow one
   triangle slot and count + CDT_SUPER_VERTICES point and adjacency slots. */
static inline void cdt_cap_seed_rows(cdt_topology_view mesh, deps_xy *vertices, const deps_xy *points,
                                     size_t count, cdt_bulk_box box)
{
    deps_xy seed[CDT_SUPER_VERTICES];
    cdt_super_triangle(box, seed);
    memcpy(vertices, seed, sizeof(seed));
    const cdt_triangle_row triangle = {{0, 1, 2}, {UINT_MAX, UINT_MAX, UINT_MAX}};
    cdt_triangle_write(mesh, 0, triangle);
    memcpy(vertices + CDT_SUPER_VERTICES, points, count * sizeof(*points));
    for (unsigned i = 0; i < CDT_SUPER_VERTICES; ++i) mesh.adjacent[i] = 0;
    for (size_t i = 0; i < count; ++i) mesh.adjacent[CDT_SUPER_VERTICES + i] = UINT_MAX;
}

#endif
