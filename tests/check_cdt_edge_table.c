#include "cdt_edge_table.h"

#include <stdio.h>

#define CHECK(x) do { if (!(x)) { fprintf(stderr, "CDT edge table check failed at line %d\n", __LINE__); return 1; } } while (0)

enum { key_count = 257 };

static uint64_t key(unsigned i)
{
    return cdt_edge_key(i + 1, i);
}

static uint32_t next(uint32_t *state)
{
    *state = *state * UINT32_C(1664525) + UINT32_C(1013904223);
    return *state;
}

int main(void)
{
    union { cdt_edge_entry align; unsigned char data[32768]; } storage;
    cdt_cap_scratch scratch = {storage.data, sizeof(storage.data), 0, 0};
    cdt_edge_table table = {&scratch, NULL, 0, 0, 1};
    unsigned char present[key_count] = {0};
    uint32_t values[key_count];
    uint32_t *entry = NULL;
    const cdt_edge_pair pair = cdt_edge_pair_make(UINT32_MAX, UINT32_MAX-1);
    CHECK(pair.v1 == UINT32_MAX-1 && pair.v2 == UINT32_MAX);
    CHECK(cdt_edge_pair_key(pair) == UINT64_C(0xfffffffeffffffff));
    CHECK(cdt_edge_key(UINT32_MAX-1, UINT32_MAX) == cdt_edge_pair_key(pair));
    CHECK(cdt_edge_key(UINT32_MAX, 0) == UINT32_MAX && cdt_edge_key(0, 0) == 0);
    for (unsigned i = 0; i < key_count; ++i) {
        CHECK(cdt_edge_insert(&table, key(i), i, &entry) == 1 && *entry == i);
        present[i] = 1;
        values[i] = i;
    }
    uint32_t seed = 73341;
    for (unsigned step = 0; step < 40000; ++step) {
        const unsigned i = next(&seed) % key_count;
        const unsigned op = next(&seed) >> 28;
        if (op < 7) {
            const uint32_t value = next(&seed);
            CHECK(cdt_edge_insert(&table, key(i), value, &entry) == !present[i]);
            if (!present[i]) values[i] = value;
            CHECK(*entry == values[i]);
            present[i] = 1;
            if (op & 1) *entry = values[i] = UINT32_MAX;
        } else if (op < 13) {
            cdt_edge_erase(&table, key(i));
            present[i] = 0;
        } else if (op == 13) {
            const uint32_t value = next(&seed);
            CHECK(cdt_edge_assign(&table, key(i), value));
            present[i] = 1;
            values[i] = value;
        } else if (step % 233 == 0) {
            cdt_edge_clear(&table);
            memset(present, 0, sizeof present);
        }
        for (unsigned j = 0; j < key_count; ++j) {
            entry = cdt_edge_find(table, key(j));
            CHECK(present[j] ? entry && *entry == values[j] : !entry);
        }
    }
    cdt_edge_clear(&table);
    memset(table.entries, 0, table.capacity * sizeof(*table.entries));
    table.epoch = 1;
    // Seed a bucket from epoch 1. Wrapping to epoch 1 must clear that row.
    CHECK(cdt_edge_insert(&table, 0, 31, &entry) == 1);
    table.epoch = UINT32_MAX;
    cdt_edge_clear(&table);
    CHECK(table.epoch == 1 && cdt_edge_insert(&table, 0, 53, &entry) == 1 && *entry == 53);

    cdt_cap_scratch short_scratch = {storage.data, 8 * sizeof(cdt_edge_entry), 0, 0};
    cdt_edge_table short_table = {&short_scratch, NULL, 0, 0, 1};
    for (unsigned i = 0; i < 4; ++i) CHECK(cdt_edge_insert(&short_table, key(i), i, &entry) == 1);
    uint32_t *before = entry;
    CHECK(cdt_edge_insert(&short_table, key(4), 4, &entry) == -1 && entry == before && short_table.count == 4);
    CHECK(cdt_edge_reserve(&short_table, 4) && !cdt_edge_reserve(&short_table, SIZE_MAX));
    CHECK(!cdt_edge_assign(&short_table, key(4), 5));
    CHECK(short_scratch.used == short_scratch.capacity && !cdt_edge_find(short_table, key(4)));
    CHECK(cdt_edge_assign(&short_table, key(0), 37));
    CHECK(cdt_edge_insert(&short_table, key(0), 0, &entry) == 0 && *entry == 37);
    *entry = 0;
    for (unsigned i = 0; i < 4; ++i) {
        entry = cdt_edge_find(short_table, key(i));
        CHECK(entry && *entry == i);
    }
    puts("CDT edge table: 40000 differential mutations and exhaustion checks pass");
    return 0;
}
