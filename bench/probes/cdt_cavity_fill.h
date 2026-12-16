// Adapted from CDT Triangulation.hpp at
// ec03b309fd18102ab1da069f2edf3b37be5d1fb3. See ../../3rd/cdt/LICENSE.
// SPDX-License-Identifier: MPL-2.0
#ifndef COACD_CDT_CAVITY_FILL_H
#define COACD_CDT_CAVITY_FILL_H

#include "cdt_edge_table.h"
#include "cdt_predicates.h"
#include "cdt_triangle_rows.h"
#include "deps.h"

typedef struct cdt_cavity_task {
    unsigned first, last, triangle, parent;
    unsigned char parent_side;
} cdt_cavity_task;

struct cdt_cavity_task_alignment { char pad; cdt_cavity_task task; };

typedef struct cdt_cavity_tasks {
    cdt_cap_scratch *arena;
    cdt_cavity_task *items;
    size_t count, capacity;
} cdt_cavity_tasks;

static inline int cdt_cavity_push(cdt_cavity_tasks *tasks, cdt_cavity_task task)
{
    if (tasks->count == tasks->capacity) {
        const size_t limit = PTRDIFF_MAX / sizeof(task);
        if (tasks->count == limit) return 0;
        const size_t left = limit - tasks->count;
        const size_t growth = tasks->count ? tasks->count : 1;
        const size_t capacity = tasks->count + (growth < left ? growth : left);
        cdt_cavity_task *next = (cdt_cavity_task *)cdt_cap_take(tasks->arena, capacity, sizeof(task),
                                     offsetof(struct cdt_cavity_task_alignment, task));
        if (!next) return 0;
        if (tasks->count) memcpy(next, tasks->items, tasks->count * sizeof(task));
        tasks->items = next;
        tasks->capacity = capacity;
    }
    memcpy(tasks->items + tasks->count, &task, sizeof(task));
    ++tasks->count;
    return 1;
}

static inline unsigned cdt_cavity_delaunay_point(const unsigned char *points, const unsigned *poly,
                                                 unsigned first, unsigned last)
{
    assert(last - first > 1);
    const cdt_point2 a = cdt_point_read(points, poly[first]), b = cdt_point_read(points, poly[last]);
    unsigned chosen = first + 1;
    cdt_point2 c = cdt_point_read(points, poly[chosen]);
    for (unsigned i = first + 1; i < last; ++i) {
        const cdt_point2 p = cdt_point_read(points, poly[i]);
        if (cdt_incircle(a.x, a.y, b.x, b.y, c.x, c.y, p.x, p.y) > 0) {
            chosen = i;
            c = p;
        }
    }
    return chosen;
}

static inline int cdt_cavity_link_boundary(cdt_topology_view mesh, const cdt_edge_table *outer,
                                          unsigned triangle, unsigned side, unsigned a, unsigned b)
{
    uint32_t *entry = cdt_edge_find(*outer, cdt_edge_key(a, b));
    if (!entry) return 0;
    const uint32_t other = *entry;
    if (other != UINT_MAX) {
        assert(other != triangle);
        cdt_triangle_set_neighbor(mesh, triangle, side, other);
        const cdt_triangle_row row = cdt_triangle_read(mesh.triangles, other);
        cdt_triangle_set_neighbor(mesh, other, cdt_triangle_edge_slot(row.vertices, a, b), triangle);
    } else {
        *entry = triangle;
    }
    return 1;
}

/* Reuse IDs and task capacity across the two cavity sides. No topology or
   point span can grow here. Internal partial writes on failure are discarded
   by the one-shot cap; the external prepared/output state is not published. */
static inline deps_status cdt_cavity_fill(cdt_topology_view mesh, const unsigned char *points,
                                         const unsigned *poly, unsigned count,
                                         unsigned root, unsigned parent, const cdt_edge_table *outer,
                                         const unsigned *reuse, size_t *reuse_count, cdt_cavity_tasks *tasks)
{
    assert(count > 2 && tasks->arena);
    tasks->count = 0;
    const cdt_cavity_task first = {0, count - 1, root, parent, 0};
    if (!cdt_cavity_push(tasks, first)) return DEPS_OUT_OF_MEMORY;
    while (tasks->count) {
        const cdt_cavity_task task = tasks->items[--tasks->count];
        assert(task.last - task.first > 1 && task.triangle != UINT_MAX && task.parent != UINT_MAX);
        const unsigned mid = cdt_cavity_delaunay_point(points, poly, task.first, task.last);
        const unsigned a = poly[task.first], b = poly[task.last], c = poly[mid];

        // Push the later child first so the earlier child is processed first.
        for (unsigned char side = 1; side <= 2; ++side) {
            const unsigned begin = side == 1 ? mid : task.first;
            const unsigned end = side == 1 ? task.last : mid;
            if (end - begin > 1) {
                assert(*reuse_count);
                const unsigned next = reuse[--*reuse_count];
                const cdt_cavity_task child = {begin, end, next, task.triangle, side};
                if (!cdt_cavity_push(tasks, child)) return DEPS_OUT_OF_MEMORY;
            } else if (!cdt_cavity_link_boundary(mesh, outer, task.triangle, side, c, side == 1 ? b : a)) {
                return DEPS_ERROR;
            }
        }

        // Attach to the parent only after resolving both sides.
        cdt_triangle_set_neighbor(mesh, task.parent, task.parent_side, task.triangle);
        cdt_triangle_set_neighbor(mesh, task.triangle, 0, task.parent);
        const unsigned vertices[3] = {a, b, c};
        memcpy(mesh.triangles + task.triangle * sizeof(cdt_triangle_row) + offsetof(cdt_triangle_row, vertices),
               vertices, sizeof(vertices));
        cdt_triangle_attach(mesh, c, task.triangle);
    }
    return DEPS_OK;
}

#endif
