#ifndef COACD_SCRATCH_ARENA_H
#define COACD_SCRATCH_ARENA_H

#include <stddef.h>
#include <stdint.h>

typedef struct scratch_arena {
    unsigned char *data;
    size_t capacity, used, peak;
} scratch_arena;

/* Borrow uninitialized storage from a caller-owned block. Alignment must be
   a power of two. Empty or failed requests leave both counters unchanged. */
static inline void *scratch_take(scratch_arena *arena, size_t count, size_t width, size_t alignment)
{
    if (!arena->data || arena->capacity > PTRDIFF_MAX || arena->used > arena->capacity ||
        !count || !width || !alignment || (alignment & (alignment - 1))) return NULL;
    const size_t left = arena->capacity - arena->used;
    unsigned char *cursor = arena->data + arena->used;
    const size_t pad = (0 - (uintptr_t)cursor) & (alignment - 1);
    if (pad > left || count > (left - pad) / width) return NULL;
    arena->used += pad + count * width;
    if (arena->peak < arena->used) arena->peak = arena->used;
    return cursor + pad;
}

/* Invalidate slices above mark. Earlier slices and the high-water mark remain. */
static inline int scratch_rewind(scratch_arena *arena, size_t mark)
{
    if (mark > arena->used) return 0;
    arena->used = mark;
    return 1;
}

#endif
