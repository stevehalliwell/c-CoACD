#include "cdt_cavity_fill.h"
#include <stdio.h>

#define CHECK(c) do { if (!(c)) { fprintf(stderr, "CDT cavity check failed at line %d\n", __LINE__); return 0; } } while (0)
#define NONE UINT_MAX

static int same_row(cdt_triangle_row a, cdt_triangle_row b)
{
    for (unsigned i = 0; i < 3; ++i)
        if (a.vertices[i] != b.vertices[i] || a.neighbors[i] != b.neighbors[i]) return 0;
    return 1;
}

static int fill(unsigned outer_slot, unsigned capacity)
{
    static const cdt_point2 points[] = {{0, 0}, {0.5, 1}, {2, 0.5}, {3.5, 1}, {4, 0}};
    static const unsigned poly[] = {0, 1, 2, 3, 4}, reuse[] = {1, 2};
    static const cdt_triangle_row empty = {{NONE, NONE, NONE}, {NONE, NONE, NONE}};
    cdt_triangle_row rows[5] = {empty, empty, empty, empty, empty};
    rows[4].vertices[outer_slot] = 4;
    rows[4].vertices[cdt_triangle_ccw(outer_slot)] = 3;
    rows[4].vertices[cdt_triangle_cw(outer_slot)] = 5;
    unsigned adjacent[] = {NONE, NONE, NONE, NONE, NONE};
    union { cdt_cavity_task align; unsigned char bytes[256]; } storage;
    memset(storage.bytes, 0xa1, sizeof(storage.bytes));
    cdt_cap_scratch arena = {storage.bytes, capacity * sizeof(cdt_cavity_task), 0, 0};
    cdt_cavity_tasks tasks = {&arena, NULL, 0, 0};
    cdt_edge_entry slots[16] = {{0, 0, 0}};
    cdt_edge_table outer = {NULL, slots, 0, 16, 1};
    const cdt_topology_view mesh = {(unsigned char *)rows, adjacent};
    for (unsigned i = 0; i < 4; ++i) CHECK(cdt_edge_assign(&outer, cdt_edge_key(i, i+1), i == 3 ? 4 : NONE));
    size_t remaining = 2;
    const deps_status status = cdt_cavity_fill(mesh, (const unsigned char *)points, poly, 5, 0, 3,
                                               &outer, reuse, &remaining, &tasks);
    CHECK(storage.bytes[arena.capacity] == 0xa1 && arena.used == arena.peak);
    if (capacity < 3) {
        CHECK(status == DEPS_OUT_OF_MEMORY);
        CHECK(arena.used == capacity * sizeof(cdt_cavity_task));
        for (unsigned i = 0; i < 4; ++i) CHECK(same_row(rows[i], empty));
        CHECK(remaining == (capacity ? 0u : 2u));
        if (capacity) {
            CHECK(tasks.count == 1 && tasks.capacity == 1);
            CHECK(tasks.items[0].triangle == 2 && tasks.items[0].parent_side == 1);
        }
        return 1;
    }
    CHECK(status == DEPS_OK && tasks.count == 0 && remaining == 0);
    CHECK(arena.used == 3 * sizeof(cdt_cavity_task));
    const cdt_triangle_row expected[] = {
        {{0, 4, 2}, {3, 2, 1}}, {{0, 2, 1}, {0, NONE, NONE}}, {{2, 4, 3}, {0, 4, NONE}},
    };
    for (unsigned t = 0; t < 3; ++t) CHECK(same_row(rows[t], expected[t]));
    CHECK(rows[3].neighbors[0] == 0 && rows[4].neighbors[outer_slot] == 2);
    CHECK(adjacent[1] == 1 && adjacent[2] == 0 && adjacent[3] == 2);
    CHECK(*cdt_edge_find(outer, cdt_edge_key(0, 1)) == 1);
    CHECK(*cdt_edge_find(outer, cdt_edge_key(1, 2)) == 1);
    CHECK(*cdt_edge_find(outer, cdt_edge_key(2, 3)) == 2);
    CHECK(*cdt_edge_find(outer, cdt_edge_key(3, 4)) == 4);
    return 1;
}

static int boundaries(void)
{
    const cdt_point2 points[] = {{0, 0}, {0, 1}, {1, 1}, {1, 0}};
    const unsigned square[] = {0, 1, 2, 3}, triangle[] = {0, 1, 3};
    CHECK(cdt_cavity_delaunay_point((const unsigned char *)points, square, 0, 3) == 1);
    const cdt_triangle_row empty = {{NONE, NONE, NONE}, {NONE, NONE, NONE}};
    cdt_triangle_row rows[] = {empty, empty};
    unsigned adjacent[] = {NONE, NONE, NONE, NONE};
    union { cdt_cavity_task align; unsigned char bytes[64]; } memory;
    cdt_cap_scratch arena = {memory.bytes, sizeof(memory.bytes), 0, 0};
    cdt_cavity_tasks tasks = {&arena, NULL, 0, 0};
    cdt_edge_entry rows_outer[8] = {{0, 0, 0}};
    cdt_edge_table outer = {NULL, rows_outer, 0, 8, 1};
    const cdt_topology_view mesh = {(unsigned char *)rows, adjacent};
    size_t remaining = 0;
    // Missing second boundary preserves the first hanging-edge update, but
    // does not finalize the triangle or attach it to the parent.
    CHECK(cdt_edge_assign(&outer, cdt_edge_key(1, 3), NONE));
    CHECK(cdt_cavity_fill(mesh, (const unsigned char *)points, triangle, 3, 0, 1,
                          &outer, NULL, &remaining, &tasks) == DEPS_ERROR);
    CHECK(*cdt_edge_find(outer, cdt_edge_key(1, 3)) == 0);
    CHECK(same_row(rows[0], empty) && same_row(rows[1], empty));
    return 1;
}

int main(void)
{
    for (unsigned slot = 0; slot < 3; ++slot)
        if (!fill(slot, 3)) return 1;
    if (!fill(0, 0) || !fill(0, 1) || !boundaries()) return 1;
    puts("CDT cavity: ordered split, boundary, tie, and shortage checks passed");
    return 0;
}
