// Adapted from CDT Triangulation.h and Triangulation.hpp at
// ec03b309fd18102ab1da069f2edf3b37be5d1fb3. See cdt.license.txt.
// SPDX-License-Identifier: MPL-2.0
#include "cdt_cap_arena.h"
#include "cdt_cap_insert.h"
#include "cdt_cavity_discovery.h"
#include "cdt_cavity_fill.h"

typedef char cdt_cap_point_layout_check[
    sizeof(deps_xy) == sizeof(cdt_point2) && offsetof(deps_xy, x) == offsetof(cdt_point2, x) &&
    offsetof(deps_xy, y) == offsetof(cdt_point2, y) ? 1 : -1];

typedef struct cdt_cap_constraints {
    cdt_cap_scratch *arena;
    cdt_cap_mesh *mesh;
    cdt_flip_stack *flips;
    cdt_edge_table fixed;
    cdt_cavity_path cavity;
} cdt_cap_constraints;

static deps_status insert_constraint(cdt_cap_constraints *state, cdt_edge_pair edge,
                                     cdt_arena_rows *remaining, cdt_cavity_tasks *tasks)
{
    const unsigned start = edge.v1, end = edge.v2;
    if (start == end) return DEPS_OK;
    const cdt_topology_view topology = cdt_cap_mesh_topology(state->mesh);
    const unsigned parent = topology.adjacent[start];
    if (cdt_fan_has_edge(topology.triangles, parent, start, end)) return cdt_cap_fix_edge(&state->fixed, edge);

    const unsigned char *points = (const unsigned char *)state->mesh->points.items;
    const cdt_point2 a = cdt_point_read(points, start), b = cdt_point_read(points, end);
    const double tolerance = cdt_segment_tolerance(a, b);
    const cdt_fan_hit hit = cdt_fan_intersect(topology.triangles, points, parent, start, a, b, tolerance);
    if (hit.left == UINT_MAX) return DEPS_NO_RESULT;
    if (hit.triangle == UINT_MAX) {
        const deps_status status = cdt_cap_fix_edge(&state->fixed, cdt_edge_pair_make(start, hit.left));
        if (status != DEPS_OK) return status;
        return cdt_cap_push_edge(state->arena, remaining, cdt_edge_pair_make(hit.left, end)) ? DEPS_OK : DEPS_OUT_OF_MEMORY;
    }

    cdt_cavity_exit path_end;
    cdt_cavity_path *path = &state->cavity;
    deps_status status = cdt_cavity_discover(path, topology.triangles, points, &state->fixed, edge, hit,
                                             a, b, tolerance, &path_end);
    if (status != DEPS_OK) return status;
    if (path_end.after != UINT_MAX) {
        unsigned split;
        const deps_xy point = {path_end.point.x, path_end.point.y};
        status = cdt_cap_split_fixed(state->arena, state->mesh, state->flips, &state->fixed,
                                     path_end.edge, point, path_end.before, path_end.after, &split);
        if (status != DEPS_OK) return status;
        if (!cdt_cap_push_edge(state->arena, remaining, cdt_edge_pair_make(start, split)) ||
            !cdt_cap_push_edge(state->arena, remaining, cdt_edge_pair_make(split, end))) return DEPS_OUT_OF_MEMORY;
        return DEPS_OK;
    }

    cdt_cavity_ids *reuse = &path->triangles;
    assert(reuse->count >= 2);
    if (topology.adjacent[start] == reuse->items[0]) cdt_fan_pivot(topology, start);
    if (topology.adjacent[path_end.end] == reuse->items[reuse->count - 1]) cdt_fan_pivot(topology, path_end.end);
    const cdt_cavity_ids *left = &path->left, *right = &path->right;
    for (size_t i = 0; i < right->count / 2; ++i) {
        const size_t j = right->count - 1 - i;
        const unsigned id = right->items[i];
        right->items[i] = right->items[j];
        right->items[j] = id;
    }
    const unsigned root_left = reuse->items[--reuse->count];
    const unsigned root_right = reuse->items[--reuse->count];
    status = cdt_cavity_fill(topology, points, left->items, (unsigned)left->count, root_left, root_right,
                             &path->outer, reuse->items, &reuse->count, tasks);
    if (status != DEPS_OK) return status;
    status = cdt_cavity_fill(topology, points, right->items, (unsigned)right->count, root_right, root_left,
                             &path->outer, reuse->items, &reuse->count, tasks);
    if (status != DEPS_OK) return status;
    assert(reuse->count == 0);

    status = cdt_cap_fix_edge(&state->fixed, cdt_edge_pair_make(start, path_end.end));
    if (status == DEPS_OK && path_end.end != end &&
        !cdt_cap_push_edge(state->arena, remaining, cdt_edge_pair_make(path_end.end, end))) return DEPS_OUT_OF_MEMORY;
    return status;
}

static deps_status insert_constraints(cdt_cap_scratch *arena, cdt_cap_mesh *mesh, cdt_flip_stack *flips,
                                      const deps_edge *edges, size_t edge_count)
{
    cdt_cap_constraints state = {arena, mesh, flips, {arena, NULL, 0, 0, 1},
                                 {arena, {0}, {0}, {0}, {arena, NULL, 0, 0, 1}}};
    /* Reserve the input count once. Split constraints can still grow it. */
    if (!cdt_edge_reserve(&state.fixed, edge_count)) return DEPS_OUT_OF_MEMORY;
    cdt_cavity_tasks tasks = {arena, NULL, 0, 0};
    cdt_arena_rows remaining = {0};
    for (size_t i = 0; i < edge_count; ++i) {
        const cdt_edge_pair edge = cdt_edge_pair_make((unsigned)edges[i].first + CDT_SUPER_VERTICES - 1,
                                                      (unsigned)edges[i].second + CDT_SUPER_VERTICES - 1);
        if (!cdt_cap_push_edge(arena, &remaining, edge)) return DEPS_OUT_OF_MEMORY;
        while (remaining.count) {
            const cdt_edge_pair next = cdt_cap_pop_edge(&remaining);
            const deps_status status = insert_constraint(&state, next, &remaining, &tasks);
            if (status != DEPS_OK) return status;
        }
    }
    return DEPS_OK;
}

static int touches_super_triangle(const cdt_triangle_row *triangle)
{
    const unsigned *v = triangle->vertices;
    return v[0] < CDT_SUPER_VERTICES || v[1] < CDT_SUPER_VERTICES || v[2] < CDT_SUPER_VERTICES;
}

deps_status cdt_arena_prepare(const deps_xy *xy, size_t point_count,
                             const deps_edge *edges, size_t edge_count,
                             cdt_cap_buffers scratch, cdt_cap_prepared *prepared, cdt_cap_usage *usage)
{
    if (point_count < 3) return DEPS_NO_RESULT;
    if (point_count > ((size_t)INT_MAX - 4)/2 ||
        point_count > PTRDIFF_MAX/sizeof(deps_xy) || edge_count > PTRDIFF_MAX/sizeof(deps_edge) ||
        !prepared || !xy || (edge_count && !edges) ||
        (scratch.flip_capacity && !scratch.flips) || (scratch.arena_bytes && !scratch.arena) ||
        scratch.flip_capacity > PTRDIFF_MAX/sizeof(unsigned) || scratch.arena_bytes > PTRDIFF_MAX ||
        (uintptr_t)scratch.flips % offsetof(struct cdt_cap_adjacent_alignment, row) ||
        (uintptr_t)scratch.arena % CDT_CAP_ARENA_ALIGNMENT) return DEPS_ERROR;
    cdt_bulk_box box;
    if (!cdt_super_bounds(xy, point_count, &box)) return DEPS_ERROR;
    for (size_t i = 0; i < edge_count; ++i)
        if (edges[i].first < 1 || (size_t)edges[i].first > point_count ||
            edges[i].second < 1 || (size_t)edges[i].second > point_count) return DEPS_ERROR;
    deps_xy seed[CDT_SUPER_VERTICES];
    if (!cdt_super_triangle(box, seed)) return DEPS_ERROR;

    cdt_flip_stack work = {scratch.flips, scratch.flip_capacity, 0, 0};
    cdt_cap_scratch arena = {(unsigned char *)scratch.arena, scratch.arena_bytes, 0, 0};
    cdt_cap_mesh mesh = {{0}, {0}, {0}};
    if (!cdt_cap_reserve_topology(&arena, &mesh.triangles, &mesh.points, &mesh.adjacent, cdt_cap_seed_size(point_count)))
        return DEPS_OUT_OF_MEMORY;
    cdt_cap_seed_rows(cdt_cap_mesh_topology(&mesh), (deps_xy *)mesh.points.items, xy, point_count, seed);
    mesh.triangles.count = 1;
    mesh.adjacent.count = mesh.points.count = point_count + CDT_SUPER_VERTICES;
    deps_status status = cdt_cap_insert_bulk(&arena, &mesh, &work, box);
    if (status != DEPS_OK) return status;
    assert(mesh.points.count == point_count + CDT_SUPER_VERTICES && mesh.triangles.count == 2 * point_count + 1);
    if (edge_count) {
        status = insert_constraints(&arena, &mesh, &work, edges, edge_count);
        if (status != DEPS_OK) return status;
    }
    size_t count = 0;
    const cdt_triangle_row *rows = (const cdt_triangle_row *)mesh.triangles.items;
    for (size_t i = 0; i < mesh.triangles.count; ++i) count += !touches_super_triangle(rows + i);
    *prepared = (cdt_cap_prepared){rows, mesh.triangles.count, count};
    if (usage) *usage = (cdt_cap_usage){work.peak, arena.peak};
    return DEPS_OK;
}

deps_status cdt_arena_emit(cdt_cap_prepared *prepared, deps_output *triangles)
{
    typedef int row3[3];
    if (!prepared || !prepared->rows || !triangles || triangles->size > triangles->capacity ||
        triangles->capacity > PTRDIFF_MAX/sizeof(row3) || (triangles->capacity && !triangles->data)) return DEPS_ERROR;
    if (prepared->output_rows > triangles->capacity - triangles->size) return DEPS_OUT_OF_MEMORY;
    unsigned char *out = (unsigned char *)triangles->data;
    size_t size = triangles->size;
    const cdt_triangle_row *rows = (const cdt_triangle_row *)prepared->rows;
    for (size_t i = 0; i < prepared->triangle_slots; ++i) {
        if (touches_super_triangle(rows + i)) continue;
        const unsigned *v = rows[i].vertices;
        const row3 row = {(int)(v[0] - CDT_SUPER_VERTICES) + 1,
                          (int)(v[1] - CDT_SUPER_VERTICES) + 1,
                          (int)(v[2] - CDT_SUPER_VERTICES) + 1};
        memcpy(out + size * sizeof(row), row, sizeof(row));
        ++size;
    }
    triangles->size = size;
    *prepared = (cdt_cap_prepared){0};
    return DEPS_OK;
}

deps_status cdt_arena_cap(const deps_xy *xy, size_t point_count,
                         const deps_edge *edges, size_t edge_count,
                         cdt_cap_buffers scratch, cdt_cap_usage *usage, deps_output *triangles)
{
    cdt_cap_prepared prepared;
    cdt_cap_usage used;
    deps_status status = cdt_arena_prepare(xy, point_count, edges, edge_count, scratch, &prepared, &used);
    if (status != DEPS_OK) return status;
    status = cdt_arena_emit(&prepared, triangles);
    if (status == DEPS_OK && usage) *usage = used;
    return status;
}
