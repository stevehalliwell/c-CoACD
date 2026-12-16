#include "cdt_cap_arena.h"

#include <float.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#define CHECK(expr) do { if (!(expr)) { fprintf(stderr, "%s:%d: %s\n", __FILE__, __LINE__, #expr); return 1; } } while (0)

static void *unexpected_growth(void *context, size_t capacity)
{
    (void)context;
    (void)capacity;
    abort();
}

int main(void)
{
    const deps_xy xy[] = {{0, 0}, {2, 0}, {2, 2}, {0, 2}};
    const deps_edge edges[] = {{1, 2}, {2, 3}, {3, 4}, {4, 1}, {1, 3}, {2, 4}};
    /* Last two constraints cross, inserting vertex 5. Rows from pinned CDT. */
    const int expected[][3] = {{5, 3, 4}, {5, 2, 3}, {5, 1, 2}, {5, 4, 1}};
    const int guard[3] = {-91, -92, -93};
    int rows[6][3];
    for (size_t i = 0; i < 6; ++i) memcpy(rows[i], guard, sizeof(guard));
    unsigned flips[256];
    union { union cdt_cap_alignment_value align; unsigned char bytes[8192]; } slab;
    const cdt_cap_buffers full = {flips, 256, slab.bytes, sizeof(slab.bytes)};
    const deps_output output = {rows, 1, 6, NULL, unexpected_growth};
    cdt_cap_prepared prepared = {rows, 25, 26};
    cdt_cap_usage usage = {31, 32};

    cdt_cap_buffers short_span = full;
    short_span.arena = slab.bytes + 1;
    CHECK(cdt_arena_prepare(xy, 4, edges, 6, short_span, &prepared, &usage) == DEPS_ERROR);
    CHECK(prepared.rows == rows && prepared.triangle_slots == 25 && prepared.output_rows == 26);
    CHECK(usage.flip_ids == 31 && usage.arena_bytes == 32);

    const deps_xy extreme[][3] = {
        {{0, -DBL_MAX}, {1, -DBL_MAX}, {2, -DBL_MAX}},       /* center y overflow */
        {{DBL_MAX, 0}, {DBL_MAX, 1}, {DBL_MAX, 2}},          /* center x overflow */
        {{-DBL_MAX, 0}, {DBL_MAX, 0}, {0, 1}},              /* span overflow */
        {{-DBL_MAX / 6, 0}, {DBL_MAX / 6, 0}, {0, 1}},     /* outer radius overflow */
        {{0, DBL_MAX / 4}, {DBL_MAX / 5, DBL_MAX / 4}, {0, DBL_MAX / 4}}, /* upper corner overflow */
    };
    memset(&slab, 0x63, sizeof(slab));
    memset(flips, 0x63, sizeof(flips));
    for (size_t i = 0; i < sizeof(extreme) / sizeof(*extreme); ++i) {
        deps_output invalid = output;
        CHECK(cdt_arena_prepare(extreme[i], 3, NULL, 0, full, &prepared, &usage) == DEPS_ERROR);
        CHECK(cdt_arena_cap(extreme[i], 3, NULL, 0, full, &usage, &invalid) == DEPS_ERROR);
        CHECK(prepared.rows == rows && prepared.triangle_slots == 25 && prepared.output_rows == 26);
        CHECK(invalid.data == output.data && invalid.size == output.size && invalid.capacity == output.capacity);
        CHECK(usage.flip_ids == 31 && usage.arena_bytes == 32);
    }
    for (size_t i = 0; i < sizeof(slab.bytes); ++i) CHECK(slab.bytes[i] == 0x63);
    for (size_t i = 0; i < sizeof(flips); ++i) CHECK(((unsigned char *)flips)[i] == 0x63);

    CHECK(cdt_arena_prepare(xy, 4, edges, 6, full, &prepared, &usage) == DEPS_OK);
    CHECK(prepared.output_rows == 4 && usage.flip_ids > 0 && usage.arena_bytes > 0);
    const cdt_cap_prepared saved = prepared;
    const cdt_cap_usage peak = usage;
    deps_output out = output;
    out.capacity = 4;
    CHECK(cdt_arena_emit(&prepared, &out) == DEPS_OUT_OF_MEMORY);
    CHECK(prepared.rows == saved.rows && prepared.triangle_slots == saved.triangle_slots && prepared.output_rows == 4);
    CHECK(out.size == 1);
    for (size_t i = 0; i < 6; ++i) CHECK(memcmp(rows[i], guard, sizeof(guard)) == 0);
    out.capacity = 5;
    CHECK(cdt_arena_emit(&prepared, &out) == DEPS_OK && out.size == 5 && !prepared.rows);
    CHECK(cdt_arena_emit(&prepared, &out) == DEPS_ERROR);
    CHECK(memcmp(rows[1], expected, sizeof(expected)) == 0);
    CHECK(!memcmp(rows[0], guard, sizeof(guard)) && !memcmp(rows[5], guard, sizeof(guard)));

    for (size_t i = 0; i < 6; ++i) memcpy(rows[i], guard, sizeof(guard));
    out = output;
    short_span = full;
    short_span.arena_bytes = peak.arena_bytes - 1;
    slab.bytes[short_span.arena_bytes] = 0xa6;
    usage = (cdt_cap_usage){31, 32};
    CHECK(cdt_arena_cap(xy, 4, edges, 6, short_span, &usage, &out) == DEPS_OUT_OF_MEMORY);
    CHECK(out.size == 1 && usage.flip_ids == 31 && usage.arena_bytes == 32);
    CHECK(slab.bytes[short_span.arena_bytes] == 0xa6);
    for (size_t i = 0; i < 6; ++i) CHECK(memcmp(rows[i], guard, sizeof(guard)) == 0);
    const cdt_cap_buffers exact = {flips, peak.flip_ids, slab.bytes, peak.arena_bytes};
    CHECK(cdt_arena_cap(xy, 4, edges, 6, exact, &usage, &out) == DEPS_OK && out.size == 5);
    CHECK(usage.flip_ids == peak.flip_ids && usage.arena_bytes == peak.arena_bytes);
    CHECK(memcmp(rows[1], expected, sizeof(expected)) == 0);
    CHECK(!memcmp(rows[0], guard, sizeof(guard)) && !memcmp(rows[5], guard, sizeof(guard)));
    puts("Strict-C99 cap: ordered crossing, fixed output, alignment, extreme ranges, shortage and retry passed");
    return 0;
}
