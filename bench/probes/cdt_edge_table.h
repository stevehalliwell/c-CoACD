#ifndef COACD_CDT_EDGE_TABLE_H
#define COACD_CDT_EDGE_TABLE_H

#include "cdt_cap_scratch.h"

#include <stdint.h>
#include <string.h>

typedef struct cdt_edge_pair {
    uint32_t v1, v2;
} cdt_edge_pair;

static inline cdt_edge_pair cdt_edge_pair_make(uint32_t a, uint32_t b)
{
    const cdt_edge_pair pair = {a < b ? a : b, a < b ? b : a};
    return pair;
}

/* Endpoints are canonicalized once at construction. */
static inline uint64_t cdt_edge_pair_key(cdt_edge_pair pair)
{
    return ((uint64_t)pair.v1 << 32) | pair.v2;
}

static inline uint64_t cdt_edge_key(uint32_t a, uint32_t b)
{
    return cdt_edge_pair_key(cdt_edge_pair_make(a, b));
}

typedef struct cdt_edge_entry {
    uint64_t key;
    uint32_t value, epoch;
} cdt_edge_entry;

struct cdt_edge_entry_alignment { char pad; cdt_edge_entry entry; };

typedef struct cdt_edge_table {
    cdt_cap_scratch *arena;
    cdt_edge_entry *entries;
    size_t count, capacity;
    uint32_t epoch; /* Initialize to 1; zero marks unused storage. */
} cdt_edge_table;

static inline size_t cdt_edge_home(uint64_t key, size_t mask)
{
    key = (key ^ (key >> 30)) * UINT64_C(0xbf58476d1ce4e5b9);
    key = (key ^ (key >> 27)) * UINT64_C(0x94d049bb133111eb);
    return (size_t)(key ^ (key >> 31)) & mask;
}

/* At most half the buckets are occupied, so a probe always finds an empty
   slot. No lookup depends on the order in which buckets are visited. */
static inline cdt_edge_entry *cdt_edge_probe(cdt_edge_table table, uint64_t key)
{
    const size_t mask = table.capacity - 1;
    size_t at = cdt_edge_home(key, mask);
    while (table.entries[at].epoch == table.epoch && table.entries[at].key != key)
        at = (at+1) & mask;
    return &table.entries[at];
}

static inline uint32_t *cdt_edge_find(cdt_edge_table table, uint64_t key)
{
    if (!table.count) return NULL;
    cdt_edge_entry *entry = cdt_edge_probe(table, key);
    return entry->epoch == table.epoch ? &entry->value : NULL;
}

static inline int cdt_edge_reserve(cdt_edge_table *table, size_t count)
{
    if (count <= table->capacity/2) return 1;
    const size_t max = PTRDIFF_MAX / sizeof(cdt_edge_entry);
    size_t capacity = table->capacity ? table->capacity : 8;
    while (count > capacity/2) {
        if (capacity > max/2) return 0;
        capacity *= 2;
    }
    cdt_edge_entry *entries = (cdt_edge_entry *)cdt_cap_take(table->arena, capacity, sizeof(*entries),
        offsetof(struct cdt_edge_entry_alignment, entry));
    if (!entries) return 0;
    const cdt_edge_entry empty = {0, 0, 0};
    for (size_t i = 0; i < capacity; ++i) memcpy(entries+i, &empty, sizeof(empty));
    const cdt_edge_table next = {table->arena, entries, table->count, capacity, table->epoch};
    for (size_t i = 0; i < table->capacity; ++i) {
        const cdt_edge_entry item = table->entries[i];
        if (item.epoch == table->epoch) *cdt_edge_probe(next, item.key) = item;
    }
    *table = next;
    return 1;
}

/* 1 inserts, 0 finds an existing key, -1 means no scratch. On -1 the
   table and out are unchanged. Duplicate insertion preserves the old value. */
static inline int cdt_edge_insert(cdt_edge_table *table, uint64_t key, uint32_t value, uint32_t **out)
{
    cdt_edge_entry *entry = table->capacity ? cdt_edge_probe(*table, key) : NULL;
    if (entry && entry->epoch == table->epoch) {
        *out = &entry->value;
        return 0;
    }
    if (table->count == table->capacity/2) {
        if (!cdt_edge_reserve(table, table->count + 1)) return -1;
        entry = cdt_edge_probe(*table, key);
    }
    const cdt_edge_entry item = {key, value, table->epoch};
    *entry = item;
    ++table->count;
    *out = &entry->value;
    return 1;
}

static inline int cdt_edge_assign(cdt_edge_table *table, uint64_t key, uint32_t value)
{
    uint32_t *out;
    const int inserted = cdt_edge_insert(table, key, value, &out);
    if (inserted < 0) return 0;
    if (!inserted) *out = value;
    return 1;
}

static inline void cdt_edge_erase(cdt_edge_table *table, uint64_t key)
{
    if (!table->count) return;
    cdt_edge_entry *entries = table->entries;
    cdt_edge_entry *entry = cdt_edge_probe(*table, key);
    if (entry->epoch != table->epoch) return;
    const size_t mask = table->capacity-1;
    size_t hole = (size_t)(entry - entries);
    // Move entries whose probe path crosses the hole, including wraparound.
    for (size_t at = (hole+1) & mask; entries[at].epoch == table->epoch; at = (at+1) & mask) {
        const size_t home = cdt_edge_home(entries[at].key, mask);
        if (((at-home) & mask) >= ((at-hole) & mask)) {
            entries[hole] = entries[at];
            hole = at;
        }
    }
    entries[hole].epoch = 0;
    --table->count;
}

static inline void cdt_edge_clear(cdt_edge_table *table)
{
    table->count = 0;
    if (++table->epoch == 0) {
        if (table->capacity) memset(table->entries, 0, table->capacity * sizeof(*table->entries));
        table->epoch = 1;
    }
}

#endif
