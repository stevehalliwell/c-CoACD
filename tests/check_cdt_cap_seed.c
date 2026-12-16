#include "cdt_cap_seed.h"

#include <stdint.h>
#include <stdio.h>

#define CHECK(expr) do { if (!(expr)) { fprintf(stderr, "%s:%d: %s\n", __FILE__, __LINE__, #expr); return 0; } } while (0)

static int filled(const void *bytes, size_t size, unsigned char value)
{
    const unsigned char *p = bytes;
    for (size_t i = 0; i < size; ++i) if (p[i] != value) return 0;
    return 1;
}

static int check_seed(size_t count)
{
    deps_xy input[1001], vertices[1105];
    unsigned adjacent[1105];
    cdt_triangle_row triangles[2204];
    for (size_t i = 0; i < count; ++i) {
        const deps_xy p = {i % 2 ? -(double)i : (double)i, i % 3 ? (double)i / 32. : -0.};
        input[i] = p;
    }
    const size_t rows = count + CDT_SUPER_VERTICES;
    cdt_bulk_box box;
    CHECK(cdt_super_bounds(input, count, &box));
    deps_xy seed[CDT_SUPER_VERTICES];
    CHECK(cdt_super_triangle(box, seed));
    memset(vertices, 0x63, sizeof(vertices));
    memset(adjacent, 0x63, sizeof(adjacent));
    memset(triangles, 0x63, sizeof(triangles));
    const cdt_topology_view mesh = {(unsigned char *)triangles, adjacent};
    cdt_cap_seed_rows(mesh, vertices, input, count, seed);
    CHECK(memcmp(vertices, seed, sizeof(seed)) == 0);
    CHECK(memcmp(vertices + CDT_SUPER_VERTICES, input, count * sizeof(*input)) == 0);
    for (unsigned i = 0; i < CDT_SUPER_VERTICES; ++i) CHECK(adjacent[i] == 0);
    for (size_t i = CDT_SUPER_VERTICES; i < rows; ++i) CHECK(adjacent[i] == UINT_MAX);
    for (unsigned i = 0; i < 3; ++i) {
        CHECK(triangles[0].vertices[i] == i);
        CHECK(triangles[0].neighbors[i] == UINT_MAX);
    }
    CHECK(filled(vertices + rows, sizeof(vertices) - rows * sizeof(*vertices), 0x63));
    CHECK(filled(adjacent + rows, sizeof(adjacent) - rows * sizeof(*adjacent), 0x63));
    CHECK(filled(triangles + 1, sizeof(triangles) - sizeof(*triangles), 0x63));
    return 1;
}

static int check_capacity(size_t count)
{
    const cdt_cap_seed_capacity got = cdt_cap_seed_size(count);
    const uint64_t triangles = 2 * (uint64_t)count + 1, vertices = (uint64_t)count + 3;
    CHECK(got.triangles == (count < 1000 ? triangles : triangles * 11 / 10));
    CHECK(got.vertices == (count < 1000 ? vertices : vertices * 11 / 10));
    return 1;
}

int main(void)
{
    const size_t counts[] = {3, 4, 16, 999, 1000, 1001};
    for (size_t i = 0; i < sizeof(counts) / sizeof(*counts); ++i) {
        if (!check_seed(counts[i])) return 1;
    }
    for (size_t n = 3; n <= 65536; ++n) if (!check_capacity(n)) return 1;
    const size_t max_count = ((size_t)INT_MAX - 4) / 2;
    for (size_t n = max_count - 127; n <= max_count; ++n) if (!check_capacity(n)) return 1;
    puts("6 cap seed span cases and 65662 capacity checks passed");
    return 0;
}
