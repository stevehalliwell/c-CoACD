#include "cdt_cavity_discovery.h"

#include <stdio.h>

#define CHECK(expr) do { if (!(expr)) { fprintf(stderr, "%s:%d: %s\n", __FILE__, __LINE__, #expr); return 0; } } while (0)

enum walk_mode { FULL, ON_LINE, FIXED };

static int has_outer(cdt_edge_table table, unsigned a, unsigned b, unsigned expected)
{
    const uint32_t *slot = cdt_edge_find(table, cdt_edge_key(a, b));
    return slot && *slot == expected;
}

static int check_walk(unsigned rotation, enum walk_mode mode, size_t capacity, size_t *used)
{
    /* Walk around both sides of the spur 1--3. External neighbors are
       represented by IDs; discovery never reads their rows. */
    const cdt_triangle_row source[] = {
        {{0, 2, 1}, {10, 1, 11}}, {{1, 2, 3}, {0, 2, 3}}, {{3, 2, 4}, {1, 13, 3}},
        {{3, 4, 1}, {2, 4, 1}}, {{1, 4, 5}, {3, 14, 15}},
    };
    cdt_triangle_row rows[5];
    for (unsigned i = 0; i < 5; ++i, rotation /= 3) {
        for (unsigned slot = 0; slot < 3; ++slot) {
            const unsigned from = (slot + rotation % 3) % 3;
            rows[i].vertices[slot] = source[i].vertices[from];
            rows[i].neighbors[slot] = source[i].neighbors[from];
        }
    }
    const cdt_point2 points[] = {{0, 0}, {2, 2}, {1, -1}, {2, 1}, {3, mode == FULL ? -1 : 0}, {4, 0}};
    const cdt_fan_hit hit = {0, 1, 2};
    union { cdt_edge_entry align; unsigned char bytes[1024]; } storage;
    union { cdt_edge_entry align; unsigned char bytes[128]; } fixed_storage;
    CHECK(capacity <= sizeof(storage.bytes));
    memset(storage.bytes, 0x6d, sizeof(storage.bytes));
    cdt_cap_scratch arena = {storage.bytes, capacity, 0, 0};
    cdt_cap_scratch fixed_arena = {fixed_storage.bytes, sizeof(fixed_storage.bytes), 0, 0};
    cdt_edge_table fixed = {&fixed_arena, NULL, 0, 0, 1};
    if (mode == FIXED) {
        CHECK(cdt_edge_assign(&fixed, cdt_edge_key(2, 3), 0));
        CHECK(cdt_edge_assign(&fixed, cdt_edge_key(3, 4), 0));
    }
    cdt_cavity_path path = {&arena, {0}, {0}, {0}, {&arena, NULL, 0, 0, 1}};
    for (unsigned pass = 0; pass < 2; ++pass) {
        const cdt_cavity_exit sentinel = {10, 11, 12, {13, 14}, {15, 16}};
        cdt_cavity_exit out = sentinel;
        const deps_status status = cdt_cavity_discover(&path, (const unsigned char *)rows,
            (const unsigned char *)points, &fixed, cdt_edge_pair_make(0, 5), hit,
            points[0], points[5], cdt_segment_tolerance(points[0], points[5]), &out);
        CHECK(arena.peak == arena.used && arena.used <= capacity);
        for (size_t i = capacity; i < sizeof(storage.bytes); ++i) CHECK(storage.bytes[i] == 0x6d);
        if (!used) {
            CHECK(status == DEPS_OUT_OF_MEMORY);
            CHECK(out.end == 10 && out.before == 11 && out.after == 12 && out.edge.v1 == 13 && out.edge.v2 == 14 &&
                  out.point.x == 15 && out.point.y == 16);
            return 1;
        }
        CHECK(status == DEPS_OK);
        if (pass == 0) *used = arena.used;
        CHECK(arena.used == *used);
        CHECK(has_outer(path.outer, 0, 1, 11) && has_outer(path.outer, 0, 2, 10));
        const unsigned ids[] = {0, 1, 2, 3, 4};
        const unsigned fixed_left[] = {0, 1, 3}, fixed_right[] = {0, 2};
        const unsigned online_left[] = {0, 1, 3, 4}, online_right[] = {0, 2, 4};
        const unsigned full_left[] = {0, 1, 3, 1, 5}, full_right[] = {0, 2, 4, 5};
        const size_t triangles = mode == FULL ? 5 : mode == ON_LINE ? 3 : 2;
        const size_t left = mode == FULL ? 5 : mode == ON_LINE ? 4 : 3;
        const size_t right = mode == FULL ? 4 : mode == ON_LINE ? 3 : 2;
        CHECK(path.triangles.count == triangles && path.left.count == left && path.right.count == right);
        CHECK(!memcmp(path.triangles.items, ids, triangles * sizeof(unsigned)));
        CHECK(!memcmp(path.left.items, mode == FULL ? full_left : mode == ON_LINE ? online_left : fixed_left,
                      left * sizeof(unsigned)));
        CHECK(!memcmp(path.right.items, mode == FULL ? full_right : mode == ON_LINE ? online_right : fixed_right,
                      right * sizeof(unsigned)));
        if (mode == FIXED) {
            CHECK(out.before == 1 && out.after == 2 && out.edge.v1 == 2 && out.edge.v2 == 3);
            CHECK(out.point.x == 1.5 && out.point.y == 0 && path.outer.count == 3);
            CHECK(has_outer(path.outer, 1, 3, 3));
        } else if (mode == ON_LINE) {
            CHECK(out.end == 4 && out.after == UINT_MAX && path.outer.count == 5);
            CHECK(has_outer(path.outer, 1, 3, 3) && has_outer(path.outer, 3, 4, 3) && has_outer(path.outer, 2, 4, 13));
        } else {
            CHECK(out.end == 5 && out.after == UINT_MAX && path.outer.count == 6);
            CHECK(has_outer(path.outer, 1, 3, UINT_MAX) && has_outer(path.outer, 2, 4, 13));
            CHECK(has_outer(path.outer, 1, 5, 15) && has_outer(path.outer, 4, 5, 14));
        }
    }
    return 1;
}

int main(void)
{
    size_t shortages = 0;
    for (enum walk_mode mode = FULL; mode <= FIXED; ++mode) {
        size_t used;
        if (!check_walk(0, mode, 1024, &used)) return 1;
        const size_t exact = used;
        for (unsigned rotation = 0; rotation < 243; ++rotation) {
            if (!check_walk(rotation, mode, exact, &used) || used != exact) return 1;
        }
        for (size_t size = 0; size < exact; ++size) {
            if (!check_walk(0, mode, size, NULL)) return 1;
            ++shortages;
        }
    }
    printf("729 rotated cavity walks with reuse and %zu short spans passed\n", shortages);
    return 0;
}
