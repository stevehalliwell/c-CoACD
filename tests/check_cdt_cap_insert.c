#include "cdt_cap_insert.h"

#include <stdio.h>

#define CHECK(expr) do { if (!(expr)) { fprintf(stderr, "%s:%d: %s\n", __FILE__, __LINE__, #expr); return 0; } } while (0)

typedef union test_storage {
    unsigned char bytes[2048];
    cdt_triangle_row triangle_align;
    deps_xy point_align;
    cdt_edge_entry edge_align;
    cdt_bulk_task task_align;
} test_storage;

static int load_mesh(cdt_cap_scratch *arena, cdt_cap_mesh *mesh, cdt_cap_seed_capacity capacity,
                     const cdt_triangle_row *triangles, size_t triangle_count,
                     const deps_xy *points, const unsigned *adjacent, size_t point_count)
{
    if (!cdt_cap_reserve_topology(arena, &mesh->triangles, &mesh->points, &mesh->adjacent, capacity)) return 0;
    memcpy(mesh->triangles.items, triangles, triangle_count * sizeof(*triangles));
    memcpy(mesh->points.items, points, point_count * sizeof(*points));
    memcpy(mesh->adjacent.items, adjacent, point_count * sizeof(*adjacent));
    mesh->triangles.count = triangle_count;
    mesh->points.count = mesh->adjacent.count = point_count;
    return 1;
}

enum bulk_mode { REWIND, RETAIN_GROWTH, DECLINE, SHORT_SCHEDULE };

static int check_bulk(enum bulk_mode mode)
{
    const unsigned none = UINT_MAX;
    const cdt_triangle_row initial[] = {{{0, 1, 2}, {none, none, none}}};
    const deps_xy points[] = {{0, 0}, {4, 0}, {0, 4}, {mode == DECLINE ? 0 : 1, mode == DECLINE ? 0 : 1}};
    const unsigned adjacent[] = {0, 0, 0, none};
    const cdt_triangle_row expected[] = {
        {{0, 1, 3}, {none, 1, 2}}, {{1, 2, 3}, {none, 2, 0}}, {{2, 0, 3}, {none, 0, 1}},
    };
    test_storage storage;
    cdt_cap_scratch arena = {storage.bytes, sizeof(storage.bytes), 0, 0};
    cdt_cap_mesh mesh = {{0}, {0}, {0}};
    const cdt_cap_seed_capacity capacity = {mode == RETAIN_GROWTH ? 1u : 3u, 4};
    unsigned todo[8] = {99};
    cdt_flip_stack work = {todo, 8, 1, 1};
    CHECK(load_mesh(&arena, &mesh, capacity, initial, 1, points, adjacent, 4));
    const size_t mark = arena.used;
    if (mode == SHORT_SCHEDULE) arena.capacity = mark;
    const cdt_bulk_box box = {{1, 1}, {1, 1}};
    const deps_status status = cdt_cap_insert_bulk(&arena, &mesh, &work, box);
    if (mode == DECLINE || mode == SHORT_SCHEDULE) {
        CHECK(status == (mode == DECLINE ? DEPS_NO_RESULT : DEPS_OUT_OF_MEMORY));
        CHECK(work.size == 1 && todo[0] == 99 && work.peak == 1);
        CHECK(mesh.triangles.count == 1 && !memcmp(mesh.triangles.items, initial, sizeof(initial)));
        CHECK(!memcmp(mesh.adjacent.items, adjacent, sizeof(adjacent)));
        CHECK(mode == DECLINE ? arena.used > mark : arena.used == mark);
    } else {
        CHECK(status == DEPS_OK && work.size == 0 && work.peak == 3);
        CHECK(mesh.triangles.count == 3 && !memcmp(mesh.triangles.items, expected, sizeof(expected)));
        CHECK(((const unsigned *)mesh.adjacent.items)[3] == 0 && ((const unsigned *)mesh.adjacent.items)[2] == 1);
        CHECK(mode == REWIND ? arena.used == mark && arena.peak > mark : arena.used > mark && arena.used == arena.peak);
    }
    return 1;
}

enum edge_mode { UNCONSTRAINED, REPAIR, SHORT_FLIPS, SHORT_FIXED };

static int check_edge(enum edge_mode mode)
{
    const unsigned none = UINT_MAX;
    const deps_xy points[] = {{0, 0}, {2, 0}, {2, 2}, {0, 2}, {1, 1}};
    const unsigned adjacent[] = {0, 0, 0, 1, none};
    const cdt_triangle_row initial[] = {
        {{0, 1, 2}, {none, none, 1}}, {{0, 2, 3}, {0, none, none}},
    };
    const cdt_triangle_row expected[] = {
        {{4, 1, 2}, {2, none, 1}}, {{4, 2, 3}, {0, none, 3}},
        {{4, 0, 1}, {3, none, 0}}, {{4, 3, 0}, {1, none, 2}},
    };
    test_storage storage;
    cdt_cap_scratch arena = {storage.bytes, sizeof(storage.bytes), 0, 0};
    cdt_cap_mesh mesh = {{0}, {0}, {0}};
    const cdt_cap_seed_capacity capacity = {4, 5};
    unsigned todo[8];
    cdt_flip_stack work = {todo, mode == SHORT_FLIPS ? 2u : 8u, 0, 0};
    CHECK(load_mesh(&arena, &mesh, capacity, initial, 2, points, adjacent, mode == UNCONSTRAINED ? 5u : 4u));
    if (mode == UNCONSTRAINED) {
        CHECK(cdt_cap_insert_vertex(&arena, &mesh, &work, 4, 0) == DEPS_OK);
    } else {
        cdt_edge_table fixed = {&arena, NULL, 0, 0, 1};
        const cdt_edge_pair edge = cdt_edge_pair_make(0, 2);
        CHECK(cdt_cap_fix_edge(&fixed, edge) == DEPS_OK);
        if (mode == SHORT_FIXED) {
            CHECK(cdt_cap_fix_edge(&fixed, cdt_edge_pair_make(0, 1)) == DEPS_OK);
            CHECK(cdt_cap_fix_edge(&fixed, cdt_edge_pair_make(1, 2)) == DEPS_OK);
            CHECK(cdt_cap_fix_edge(&fixed, cdt_edge_pair_make(2, 3)) == DEPS_OK);
            arena.capacity = arena.used;
        }
        unsigned split = 77;
        const deps_status status = cdt_cap_split_fixed(&arena, &mesh, &work, &fixed, edge, points[4], 0, 1, &split);
        const uint32_t *parent = cdt_edge_find(fixed, cdt_edge_pair_key(edge));
        const uint32_t *first = cdt_edge_find(fixed, cdt_edge_key(0, 4));
        const uint32_t *second = cdt_edge_find(fixed, cdt_edge_key(2, 4));
        if (mode == REPAIR) {
            CHECK(status == DEPS_OK && split == 4 && !parent && first && second && fixed.count == 2);
        } else if (mode == SHORT_FLIPS) {
            CHECK(status == DEPS_OUT_OF_MEMORY && split == 77 && parent && !first && !second);
            CHECK(work.size == 2 && work.peak == 2 && todo[0] == 0 && todo[1] == 3);
        } else {
            CHECK(status == DEPS_OUT_OF_MEMORY && split == 77 && !parent && first && !second && fixed.count == 4);
            CHECK(work.size == 0 && work.peak == 4);
        }
    }
    CHECK(mesh.points.count == 5 && mesh.adjacent.count == 5 && mesh.triangles.count == 4);
    CHECK(!memcmp(mesh.points.items, points, sizeof(points)) && !memcmp(mesh.triangles.items, expected, sizeof(expected)));
    if (mode != SHORT_FLIPS) CHECK(work.size == 0 && work.peak == 4);
    return 1;
}

int main(void)
{
    for (enum bulk_mode mode = REWIND; mode <= SHORT_SCHEDULE; ++mode) if (!check_bulk(mode)) return 1;
    for (enum edge_mode mode = UNCONSTRAINED; mode <= SHORT_FIXED; ++mode) if (!check_edge(mode)) return 1;
    puts("8 CDT insertion, repair, shortage and rewind cases passed");
    return 0;
}
