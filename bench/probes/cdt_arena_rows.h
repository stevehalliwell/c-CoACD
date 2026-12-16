#ifndef COACD_CDT_ARENA_ROWS_H
#define COACD_CDT_ARENA_ROWS_H

#include <assert.h>
#include <stdint.h>
#include <string.h>
#include "cdt_cap_scratch.h"

typedef struct cdt_arena_rows {
    void *items;
    size_t count, capacity;
} cdt_arena_rows;

/* Row width and alignment are fixed by the caller. This view does not own
   its backing. Growth copies live rows and leaves old slices in the arena. */
static inline int cdt_rows_reserve(cdt_cap_scratch *arena, cdt_arena_rows *rows,
                                   size_t count, size_t width, size_t alignment)
{
    assert(width && alignment && rows->count <= rows->capacity);
    if (count <= rows->capacity) return 1;
    if (count > PTRDIFF_MAX / width) return 0;
    void *next = cdt_cap_take(arena, count, width, alignment);
    if (!next) return 0;
    if (rows->count) memcpy(next, rows->items, rows->count * width);
    rows->items = next;
    rows->capacity = count;
    return 1;
}

static inline int cdt_rows_append(cdt_cap_scratch *arena, cdt_arena_rows *rows,
                                  const void *row, size_t width, size_t alignment)
{
    assert(width && rows->count <= rows->capacity);
    if (rows->count == rows->capacity) {
        const size_t limit = PTRDIFF_MAX / width;
        if (rows->count >= limit) return 0;
        const size_t left = limit - rows->count;
        const size_t growth = rows->count ? rows->count : 1;
        if (!cdt_rows_reserve(arena, rows, rows->count + (growth < left ? growth : left), width, alignment)) return 0;
    }
    memcpy((unsigned char *)rows->items + rows->count * width, row, width);
    ++rows->count;
    return 1;
}

#endif
