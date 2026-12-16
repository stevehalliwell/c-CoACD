#include "cdt_triangle_rows.h"
#include <stdio.h>

#define CHECK(c) do { if (!(c)) { fprintf(stderr, "Triangle rows check failed at line %d\n", __LINE__); return 0; } } while (0)
#define NONE UINT_MAX

static int equal(cdt_triangle_row a, cdt_triangle_row b)
{
    for (unsigned i = 0; i < 3; ++i)
        if (a.vertices[i] != b.vertices[i] || a.neighbors[i] != b.neighbors[i]) return 0;
    return 1;
}

static cdt_triangle_row rotate(cdt_triangle_row a, unsigned k)
{
    cdt_triangle_row b;
    for (unsigned i = 0; i < 3; ++i) {
        b.vertices[(i+k)%3] = a.vertices[i];
        b.neighbors[(i+k)%3] = a.neighbors[i];
    }
    return b;
}

static int edge_split(unsigned k, unsigned l, unsigned slot, unsigned capacity, int boundary)
{
    const unsigned n4 = boundary ? NONE : 5, n3 = boundary ? NONE : 6;
    cdt_triangle_row rows[9] = {
        {{0, 1, 2}, {4, 1, n4}}, {{3, 2, 1}, {n3, 0, 7}},
        {{0}, {0}}, {{0}, {0}},
        {{0, 8, 1}, {NONE, NONE, 0}}, {{8, 0, 2}, {NONE, 0, NONE}},
        {{2, 9, 3}, {NONE, NONE, 1}}, {{1, 3, 9}, {1, NONE, NONE}},
        {{7, 8, 9}, {NONE, NONE, NONE}},
    };
    const cdt_triangle_row guard = rows[8];
    unsigned adj[] = {0, 0, 0, 1, NONE, NONE}, storage[] = {71, 72, 72, 72, 72, 73};
    cdt_topology_view mesh = {(unsigned char *)rows, adj};
    cdt_flip_stack stack = {storage, 1+capacity, 1, 1};
    rows[0] = rotate(rows[0], k);
    rows[1] = rotate(rows[1], l);
    rows[5] = rotate(rows[5], (slot+2)%3);
    rows[6] = rotate(rows[6], (slot+1)%3);
    CHECK(cdt_triangle_insert_on_edge(mesh, 4, 0, 1, 2, 3, &stack) == (capacity == 4));
    const cdt_triangle_row expected[] = {
        {{4, 0, 1}, {2, 4, 1}}, {{4, 1, 3}, {0, 7, 3}},
        {{4, 2, 0}, {3, n4, 0}}, {{4, 3, 2}, {1, n3, 2}},
    };
    for (unsigned t = 0; t < 4; ++t) CHECK(equal(rows[t], expected[t]));
    const unsigned pushes[] = {0, 3, 1, 2};
    CHECK(stack.size == 1+capacity && stack.peak == stack.size && storage[0] == 71);
    for (unsigned i = 0; i < 4; ++i) CHECK(storage[1+i] == (i < capacity ? pushes[i] : 72));
    CHECK(storage[5] == 73 && adj[2] == 2 && adj[4] == 0 && adj[5] == NONE && equal(rows[8], guard));
    CHECK(rows[4].neighbors[2] == 0 && rows[7].neighbors[0] == 1);
    CHECK(rows[5].neighbors[slot] == (boundary ? 0u : 2u));
    CHECK(rows[6].neighbors[slot] == (boundary ? 1u : 3u));
    return 1;
}

static int inside(unsigned slot, unsigned capacity, int boundary)
{
    const unsigned n2 = boundary ? NONE : 3;
    cdt_triangle_row rows[5] = {{{0, 1, 2}, {NONE, n2, 4}}, {{0}, {0}}, {{0}, {0}},
                              {{3, 2, 1}, {NONE, NONE, NONE}}, {{2, 0, 4}, {NONE, NONE, NONE}}};
    rows[3].neighbors[slot] = rows[4].neighbors[slot] = 0;
    unsigned adj[] = {0, 0, 0, NONE}, stack_ids[] = {99, 99, 99, 99};
    cdt_topology_view mesh = {(unsigned char *)rows, adj};
    cdt_flip_stack stack = {stack_ids, capacity, 0, 0};
    CHECK(cdt_triangle_insert_inside(mesh, 3, 0, 1, 2, &stack) == (capacity == 3));
    const cdt_triangle_row expected[] = {
        {{0, 1, 3}, {NONE, 1, 2}}, {{1, 2, 3}, {n2, 2, 0}}, {{2, 0, 3}, {4, 0, 1}},
    };
    for (unsigned t = 0; t < 3; ++t) CHECK(equal(rows[t], expected[t]));
    for (unsigned i = 0; i < 4; ++i) CHECK(stack_ids[i] == (i < capacity ? i : 99));
    CHECK(stack.size == capacity && stack.peak == capacity);
    CHECK(rows[3].neighbors[slot] == (boundary ? 0u : 1u) && rows[4].neighbors[slot] == 2);
    CHECK(adj[0] == 0 && adj[1] == 0 && adj[2] == 1 && adj[3] == 0);
    return 1;
}

static int flip(unsigned slot, int boundary)
{
    const unsigned n1 = boundary ? NONE : 2, n4 = boundary ? NONE : 3;
    cdt_triangle_row rows[4] = {{{1, 2, 4}, {n1, 1, NONE}}, {{4, 2, 3}, {0, NONE, n4}},
                              {{8, 9, 10}, {NONE, NONE, NONE}}, {{8, 9, 10}, {NONE, NONE, NONE}}};
    rows[2].neighbors[slot] = 0;
    rows[3].neighbors[slot] = 1;
    unsigned adj[] = {NONE, 0, 0, 1, 1};
    const cdt_topology_view mesh = {(unsigned char *)rows, adj};
    cdt_triangle_flip(mesh, 0, 1, 1, 2, 3, 4, n1, NONE, NONE, n4);
    const cdt_triangle_row first = {{4, 1, 3}, {NONE, 1, n4}}, second = {{2, 3, 1}, {NONE, 0, n1}};
    CHECK(equal(rows[0], first) && equal(rows[1], second));
    CHECK(rows[2].neighbors[slot] == (boundary ? 0u : 1u) && rows[3].neighbors[slot] == (boundary ? 1u : 0u));
    CHECK(adj[2] == 1 && adj[4] == 0);
    return 1;
}

int main(void)
{
    for (unsigned slot = 0; slot < 3; ++slot) {
        for (int boundary = 0; boundary <= 1; ++boundary) {
            if (!flip(slot, boundary)) return 1;
            for (unsigned limit = 0; limit <= 3; ++limit)
                if (!inside(slot, limit, boundary)) return 1;
            for (unsigned k = 0; k < 3; ++k)
                for (unsigned l = 0; l < 3; ++l)
                    for (unsigned limit = 0; limit <= 4; ++limit)
                        if (!edge_split(k, l, slot, limit, boundary)) return 1;
        }
    }
    puts("CDT triangle rows: 300 mutation cases passed");
    return 0;
}
