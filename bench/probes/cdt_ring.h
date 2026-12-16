#ifndef COACD_CDT_RING_H
#define COACD_CDT_RING_H

#include <stddef.h>

typedef struct cdt_ring {
    size_t capacity, count, head, tail;
} cdt_ring;

/* Return the slot to write or read. Failure changes neither ring nor slot. */
static inline int cdt_ring_push(cdt_ring *ring, size_t *slot)
{
    if (ring->count == ring->capacity) return 0;
    *slot = ring->tail;
    if (++ring->tail == ring->capacity) ring->tail = 0;
    ++ring->count;
    return 1;
}

static inline int cdt_ring_pop(cdt_ring *ring, size_t *slot)
{
    if (!ring->count) return 0;
    *slot = ring->head;
    if (++ring->head == ring->capacity) ring->head = 0;
    --ring->count;
    return 1;
}

#endif
