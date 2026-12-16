#include "cdt_cap_rows.h"

#include <stdio.h>

#define CHECK(expr) do { if (!(expr)) { fprintf(stderr, "%s:%d: %s\n", __FILE__, __LINE__, #expr); return 0; } } while (0)

typedef union storage {
    unsigned char bytes[1024];
    cdt_triangle_row triangle_align;
    cdt_edge_pair edge_align;
    deps_xy point_align;
} storage;

static size_t aligned_offset(size_t offset, size_t alignment)
{
    return offset + (alignment - offset % alignment) % alignment;
}

static int check_pair(size_t capacity, int allow_growth)
{
    storage memory;
    memset(&memory, 0x62, sizeof(memory));
    cdt_cap_scratch arena = {memory.bytes, sizeof(memory.bytes), 0, 0};
    cdt_arena_rows triangles = {0}, points = {0}, adjacent = {0};
    const cdt_cap_seed_capacity seed = {capacity, 3};
    CHECK(cdt_cap_take(&arena, 1, 1, 1) != NULL);
    CHECK(cdt_cap_reserve_topology(&arena, &triangles, &points, &adjacent, seed));
    const cdt_topology_view mesh = {(unsigned char *)triangles.items, (unsigned *)adjacent.items};
    const cdt_triangle_row first = {{2, 1, 0}, {11, 12, 13}};
    cdt_triangle_write(mesh, 0, first);
    triangles.count = 1;
    const size_t t_align = offsetof(struct cdt_cap_triangle_alignment, row);
    const size_t t_at = aligned_offset(1, t_align);
    const size_t p_at = aligned_offset(t_at + capacity * sizeof(first), offsetof(struct cdt_cap_point_alignment, row));
    const size_t a_at = aligned_offset(p_at + 3 * sizeof(deps_xy), offsetof(struct cdt_cap_adjacent_alignment, row));
    CHECK(triangles.items == memory.bytes + t_at && points.items == memory.bytes + p_at && adjacent.items == memory.bytes + a_at);
    const size_t used = a_at + 3 * sizeof(unsigned);
    CHECK(arena.used == used);
    if (!allow_growth) arena.capacity = used;
    const unsigned pair = cdt_cap_claim_triangle_pair(&arena, &triangles);
    CHECK(!memcmp(triangles.items, &first, sizeof(first)) && !memcmp(mesh.triangles, &first, sizeof(first)));
    if (capacity >= 3) {
        CHECK(pair == 1 && triangles.count == 3 && triangles.capacity == capacity && arena.used == used);
        CHECK(triangles.items == mesh.triangles);
        for (size_t i = sizeof(first); i < 3 * sizeof(first); ++i) CHECK(mesh.triangles[i] == 0x62);
    } else if (!allow_growth) {
        CHECK(pair == UINT_MAX && triangles.count == capacity && triangles.items == mesh.triangles && arena.used == used);
        if (capacity == 2) CHECK(cdt_triangle_read(mesh.triangles, 1).vertices[0] == UINT_MAX);
    } else {
        const size_t initial_growth = aligned_offset(used, t_align);
        const size_t new_at = capacity == 1 ? initial_growth + 2 * sizeof(first) : initial_growth;
        CHECK(pair == 1 && triangles.count == 3 && triangles.capacity == 4);
        CHECK(triangles.items == memory.bytes + new_at && arena.used == new_at + 4 * sizeof(first));
    }
    const size_t end = arena.used;
    CHECK(!cdt_rows_reserve(&arena, &triangles, PTRDIFF_MAX / sizeof(first) + 1, sizeof(first), t_align));
    CHECK(arena.used == end);
    return 1;
}

static int check_vertices(int allow_adjacency)
{
    storage memory;
    cdt_cap_scratch arena = {memory.bytes, sizeof(memory.bytes), 0, 0};
    cdt_arena_rows triangles = {0}, points = {0}, adjacent = {0};
    const cdt_cap_seed_capacity capacity = {1, 1};
    const deps_xy first = {-0., 12.}, second = {1., 2.};
    CHECK(cdt_cap_reserve_topology(&arena, &triangles, &points, &adjacent, capacity));
    CHECK(cdt_cap_append_vertex(&arena, &points, &adjacent, first));
    const void *old_points = points.items, *old_adjacent = adjacent.items;
    ((unsigned *)adjacent.items)[0] = 5;
    const size_t point_at = aligned_offset(arena.used, offsetof(struct cdt_cap_point_alignment, row));
    const size_t adjacency_at = aligned_offset(point_at + 2 * sizeof(deps_xy), offsetof(struct cdt_cap_adjacent_alignment, row));
    arena.capacity = allow_adjacency ? adjacency_at + 2 * sizeof(unsigned) : point_at + 2 * sizeof(deps_xy);
    CHECK(cdt_cap_append_vertex(&arena, &points, &adjacent, second) == allow_adjacency);
    CHECK(points.count == 2 && points.capacity == 2 && points.items == memory.bytes + point_at);
    CHECK(!memcmp(old_points, &first, sizeof(first)) && !memcmp(points.items, &first, sizeof(first)));
    CHECK(!memcmp((const deps_xy *)points.items + 1, &second, sizeof(second)));
    CHECK(((const unsigned *)old_adjacent)[0] == 5 && ((const unsigned *)adjacent.items)[0] == 5);
    if (allow_adjacency) {
        CHECK(adjacent.count == 2 && adjacent.items == memory.bytes + adjacency_at);
        CHECK(((const unsigned *)adjacent.items)[1] == UINT_MAX);
    } else {
        CHECK(adjacent.count == 1 && adjacent.items == old_adjacent);
    }
    CHECK(arena.used == arena.capacity && arena.peak == arena.used);
    return 1;
}

static int check_pending(void)
{
    storage memory;
    cdt_cap_scratch arena = {memory.bytes, sizeof(memory.bytes), 0, 0};
    cdt_arena_rows pending = {0};
    for (unsigned i = 0; i < 16; ++i) CHECK(cdt_cap_push_edge(&arena, &pending, cdt_edge_pair_make(i + 1, i)));
    CHECK(pending.count == 16 && pending.capacity == 16 && arena.used == 31 * sizeof(cdt_edge_pair));
    const size_t used = arena.used;
    arena.capacity = used;
    CHECK(!cdt_cap_push_edge(&arena, &pending, cdt_edge_pair_make(19, 20)) && pending.count == 16);
    for (unsigned i = 16; i > 0; --i) {
        const cdt_edge_pair p = cdt_cap_pop_edge(&pending);
        CHECK(p.v1 == i - 1 && p.v2 == i);
    }
    CHECK(cdt_cap_push_edge(&arena, &pending, cdt_edge_pair_make(0, 1)) && arena.used == used);
    return 1;
}

int main(void)
{
    if (!check_pair(1, 0) || !check_pair(1, 1) || !check_pair(2, 0) || !check_pair(2, 1) || !check_pair(3, 0) ||
        !check_vertices(0) || !check_vertices(1) || !check_pending()) return 1;
    puts("8 CDT row growth, shortage and reuse cases passed");
    return 0;
}
