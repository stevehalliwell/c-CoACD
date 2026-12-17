#ifndef COACD_CLIP_VERTEX_TABLE_H
#define COACD_CLIP_VERTEX_TABLE_H

#include <stddef.h>
#include <stdint.h>

typedef struct clip_vertex_slot {
    uint32_t key; /* Source ID + 1. Zero is empty. */
    int border;
} clip_vertex_slot;

typedef struct clip_vertex_table {
    clip_vertex_slot *slots;
    size_t capacity, count;
} clip_vertex_table;

static inline clip_vertex_slot *clip_vertex_probe(clip_vertex_table table, uint32_t key)
{
    uint32_t hash = (key ^ (key >> 16)) * UINT32_C(0x7feb352d);
    hash = (hash ^ (hash >> 15)) * UINT32_C(0x846ca68b);
    const size_t mask = table.capacity - 1;
    size_t i = (hash ^ (hash >> 16)) & mask;
    while (table.slots[i].key && table.slots[i].key != key) i = (i + 1) & mask;
    return table.slots + i;
}

/* Borrow a populated slot or claim a new one. Return NULL on shortage without
   changing the table. This monotonic table never exceeds half capacity. */
static inline clip_vertex_slot *clip_vertex_claim(clip_vertex_table *table, uint32_t vertex)
{
    const uint32_t key = vertex + 1;
    if (!key || !table->capacity) return NULL;
    clip_vertex_slot *slot = clip_vertex_probe(*table, key);
    if (slot->key) return slot;
    if (table->count == table->capacity / 2) return NULL;
    const clip_vertex_slot entry = {key, -1};
    *slot = entry;
    ++table->count;
    return slot;
}

/* New rows are disjoint, zero-initialized and owned by the caller. Old
   backing remains live until this function returns. */
static inline int clip_vertex_rehash(clip_vertex_table *table, clip_vertex_slot *slots, size_t capacity)
{
    if (!slots || capacity < 2 || (capacity & (capacity - 1)) || capacity / 2 < table->count) return 0;
    const clip_vertex_table next = {slots, capacity, table->count};
    for (size_t i = 0; i < table->capacity; ++i) {
        const clip_vertex_slot old = table->slots[i];
        if (old.key) *clip_vertex_probe(next, old.key) = old;
    }
    *table = next;
    return 1;
}

#endif
