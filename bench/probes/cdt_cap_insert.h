// Adapted from CDT Triangulation.hpp at
// ec03b309fd18102ab1da069f2edf3b37be5d1fb3. See ../../3rd/cdt/LICENSE.
// SPDX-License-Identifier: MPL-2.0
#ifndef COACD_CDT_CAP_INSERT_H
#define COACD_CDT_CAP_INSERT_H

#include "cdt_cap_rows.h"
#include "cdt_flips.h"
#include "cdt_walk.h"

typedef struct cdt_cap_mesh {
    cdt_arena_rows triangles, points, adjacent;
} cdt_cap_mesh;

static inline cdt_topology_view cdt_cap_mesh_topology(cdt_cap_mesh *mesh)
{
    const cdt_topology_view view = {(unsigned char *)mesh->triangles.items, (unsigned *)mesh->adjacent.items};
    return view;
}

/* Claim both IDs before deriving the topology view: the claim can grow the
   triangle span. Flip scratch starts fresh for each split. */
static inline int cdt_cap_write_split(cdt_cap_scratch *arena, cdt_cap_mesh *mesh, cdt_flip_stack *work,
                                      unsigned vertex, cdt_walk_hit hit)
{
    work->size = 0;
    const unsigned first = cdt_cap_claim_triangle_pair(arena, &mesh->triangles);
    if (first == UINT_MAX) return 0;
    const cdt_topology_view topology = cdt_cap_mesh_topology(mesh);
    if (hit.second == UINT_MAX)
        return cdt_triangle_insert_inside(topology, vertex, hit.first, first, first + 1, work);
    return cdt_triangle_insert_on_edge(topology, vertex, hit.first, hit.second, first, first + 1, work);
}

/* Bulk insertion runs before any constraint is fixed. */
static inline deps_status cdt_cap_insert_vertex(cdt_cap_scratch *arena, cdt_cap_mesh *mesh, cdt_flip_stack *work,
                                                unsigned vertex, unsigned parent)
{
    const unsigned char *points = (const unsigned char *)mesh->points.items;
    const unsigned start = ((const unsigned *)mesh->adjacent.items)[parent];
    const cdt_walk_hit hit = cdt_walk_locate(points, (const unsigned char *)mesh->triangles.items,
                                            start, cdt_point_read(points, vertex));
    if (hit.first == UINT_MAX) return DEPS_NO_RESULT;
    if (!cdt_cap_write_split(arena, mesh, work, vertex, hit) ||
        !cdt_flip_delaunay(cdt_cap_mesh_topology(mesh), points, NULL, vertex, work)) return DEPS_OUT_OF_MEMORY;
    return DEPS_OK;
}

struct cdt_bulk_task_alignment { char pad; cdt_bulk_task row; };

static inline deps_status cdt_cap_insert_bulk(cdt_cap_scratch *arena, cdt_cap_mesh *mesh, cdt_flip_stack *work,
                                              cdt_bulk_box box)
{
    assert(mesh->points.count >= CDT_SUPER_VERTICES && mesh->points.count <= UINT_MAX);
    const unsigned count = (unsigned)mesh->points.count - CDT_SUPER_VERTICES;
    if (!count) return DEPS_OK;
    const size_t mark = arena->used;
    const unsigned capacity = cdt_bulk_capacity(count);
    unsigned *ids = (unsigned *)cdt_cap_take(arena, count, sizeof(*ids), offsetof(struct cdt_cap_adjacent_alignment, row));
    cdt_bulk_task *tasks = (cdt_bulk_task *)cdt_cap_take(arena, capacity, sizeof(*tasks),
                                                        offsetof(struct cdt_bulk_task_alignment, row));
    if (!ids || !tasks) return DEPS_OUT_OF_MEMORY;
    const size_t reserved_end = arena->used;
    const unsigned char *points = (const unsigned char *)mesh->points.items;
    const cdt_axis_view axes[2] = {{points, sizeof(deps_xy), offsetof(deps_xy, x)},
                                  {points, sizeof(deps_xy), offsetof(deps_xy, y)}};
    cdt_bulk_order order;
    if (!cdt_bulk_begin(&order, ids, count, tasks, capacity, CDT_SUPER_VERTICES, count, box, axes)) return DEPS_ERROR;
    unsigned vertex, parent;
    int next;
    while ((next = cdt_bulk_next(&order, &vertex, &parent)) > 0) {
        const deps_status status = cdt_cap_insert_vertex(arena, mesh, work, vertex, parent);
        if (status != DEPS_OK) return status;
    }
    if (next < 0) return DEPS_ERROR;
    /* Growth can leave live triangle storage after the temporary schedule. */
    if (arena->used == reserved_end) arena->used = mark;
    return DEPS_OK;
}

static inline deps_status cdt_cap_fix_edge(cdt_edge_table *fixed, cdt_edge_pair edge)
{
    uint32_t *slot;
    return cdt_edge_insert(fixed, cdt_edge_pair_key(edge), 0, &slot) < 0 ? DEPS_OUT_OF_MEMORY : DEPS_OK;
}

/* A proper fixed crossing supplies both incident triangles. The original
   edge remains in the table during repair flips. Only publish the new vertex
   after replacing that edge with its halves. */
static inline deps_status cdt_cap_split_fixed(cdt_cap_scratch *arena, cdt_cap_mesh *mesh, cdt_flip_stack *work,
                                              cdt_edge_table *fixed, cdt_edge_pair edge, deps_xy point,
                                              unsigned before, unsigned after, unsigned *split)
{
    assert(after != UINT_MAX);
    const unsigned vertex = (unsigned)mesh->points.count;
    if (!cdt_cap_append_vertex(arena, &mesh->points, &mesh->adjacent, point)) return DEPS_OUT_OF_MEMORY;
    const cdt_walk_hit hit = {before, after};
    if (!cdt_cap_write_split(arena, mesh, work, vertex, hit) ||
        !cdt_flip_delaunay(cdt_cap_mesh_topology(mesh), (const unsigned char *)mesh->points.items,
                           fixed, vertex, work)) return DEPS_OUT_OF_MEMORY;
    cdt_edge_erase(fixed, cdt_edge_pair_key(edge));
    if (cdt_cap_fix_edge(fixed, cdt_edge_pair_make(edge.v1, vertex)) != DEPS_OK ||
        cdt_cap_fix_edge(fixed, cdt_edge_pair_make(edge.v2, vertex)) != DEPS_OK) return DEPS_OUT_OF_MEMORY;
    *split = vertex;
    return DEPS_OK;
}

#endif
