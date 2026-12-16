#include "cdt_flips.h"
#include <stdio.h>

#define CHECK(c) do { if (!(c)) { fprintf(stderr, "CDT flip check failed at line %d\n", __LINE__); return 0; } } while (0)
#define NONE UINT_MAX

static cdt_triangle_row rotate(cdt_triangle_row a, unsigned k)
{
    cdt_triangle_row b;
    for (unsigned i = 0; i < 3; ++i) {
        b.vertices[(i+k)%3] = a.vertices[i];
        b.neighbors[(i+k)%3] = a.neighbors[i];
    }
    return b;
}

static int decisions(void)
{
    const unsigned ids[][4] = {
        {3, 4, 5, 6}, {3, 0, 1, 6}, {3, 4, 0, 1}, {3, 4, 0, 6}, {3, 0, 5, 6}, {3, 4, 5, 0},
    };
    const cdt_point2 quad[] = {{0, 0}, {1, 0}, {1, 1}, {0, 1.25}};
    const unsigned modified[] = {3, 2, 2, 2, 1, 3};
    const cdt_point2 reject[] = {{0, 1}, {-1, 1}, {1, -1}, {1, 1}, {1, 2}, {2, 0.75}};
    for (unsigned test = 0; test < sizeof(ids)/sizeof(ids[0]); ++test) {
        cdt_point2 p[7] = {{0, 0}};
        const unsigned *v = ids[test];
        for (unsigned i = 0; i < 4; ++i) p[v[i]] = quad[i];
        CHECK(cdt_flip_needed((const unsigned char *)p, v[0], v[1], v[2], v[3]) == (test != 3));
        p[v[modified[test]]] = reject[test];
        CHECK(!cdt_flip_needed((const unsigned char *)p, v[0], v[1], v[2], v[3]));
    }
    return 1;
}

static int slots(unsigned k, unsigned l, int boundary)
{
    cdt_triangle_row rows[2] = {{{3, 4, 6}, {10, boundary ? NONE : 1, 12}}, {{6, 4, 5}, {0, 11, 13}}};
    rows[0] = rotate(rows[0], k);
    rows[1] = rotate(rows[1], l);
    const cdt_flip_candidate c = cdt_flip_info((const unsigned char *)rows, 0, 3);
    CHECK(c.opposite == (boundary ? NONE : 1));
    CHECK(c.v2 == 4 && c.v4 == 6 && c.n1 == 10 && c.n3 == 12);
    if (!boundary) CHECK(c.v3 == 5 && c.n2 == 11 && c.n4 == 13);
    return 1;
}

/* mode: accept, fixed (reversed endpoint key), cocircular, boundary, stack shortage. */
static int loop(unsigned mode)
{
    cdt_point2 points[7] = {{0, 0}, {0, 0}, {0, 0}, {0, 0}, {1, 0}, {1, 1}, {0, 1.25}};
    cdt_triangle_row rows[2] = {{{3, 4, 6}, {NONE, mode == 3 ? NONE : 1, NONE}},
                               {{6, 4, 5}, {0, NONE, NONE}}};
    const cdt_triangle_row old[2] = {rows[0], rows[1]};
    const cdt_triangle_row next[2] = {{{6, 3, 5}, {NONE, 1, NONE}}, {{4, 5, 3}, {NONE, 0, NONE}}};
    unsigned adjacent[7] = {NONE, NONE, NONE, 0, 0, 1, 1}, ids[] = {0, 99, 99};
    cdt_flip_stack stack = {ids, mode == 4 ? 1 : 2, 1, 1};
    cdt_edge_entry entries[8] = {{0, 0, 0}};
    cdt_edge_table table = {NULL, entries, 0, 8, 1};
    uint32_t *value = NULL;
    const cdt_topology_view mesh = {(unsigned char *)rows, adjacent};
    if (mode == 1) CHECK(cdt_edge_insert(&table, cdt_flip_edge_key(6, 4), 0, &value) == 1);
    if (mode == 2) points[6].y = 1;
    CHECK(cdt_flip_delaunay(mesh, (const unsigned char *)points, mode == 1 ? &table : NULL, 3, &stack) == (mode != 4));
    const int accepted = mode == 0 || mode == 4;
    const cdt_triangle_row *out = accepted ? next : old;
    for (unsigned t = 0; t < 2; ++t)
        for (unsigned i = 0; i < 3; ++i) {
            CHECK(rows[t].vertices[i] == out[t].vertices[i]);
            CHECK(rows[t].neighbors[i] == out[t].neighbors[i]);
        }
    CHECK(adjacent[4] == (accepted ? 1u : 0u) && adjacent[6] == (accepted ? 0u : 1u));
    CHECK(stack.size == (mode == 4 ? 1u : 0u) && stack.peak == (mode == 0 ? 2u : 1u));
    CHECK(ids[2] == 99 && (mode != 4 || (ids[0] == 0 && ids[1] == 99)));
    return 1;
}

int main(void)
{
    if (!decisions()) return 1;
    for (unsigned k = 0; k < 3; ++k)
        for (unsigned l = 0; l < 3; ++l)
            if (!slots(k, l, 0) || !slots(k, l, 1)) return 1;
    for (unsigned mode = 0; mode < 5; ++mode)
        if (!loop(mode)) return 1;
    puts("CDT flips: 35 decision, slot, and loop cases passed");
    return 0;
}
