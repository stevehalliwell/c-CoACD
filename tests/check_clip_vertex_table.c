#include "clip_vertex_table.h"

#include <stdio.h>

#define CHECK(x) do { if (!(x)) { fprintf(stderr, "%s:%d: %s\n", __FILE__, __LINE__, #x); return 1; } } while (0)

int main(void)
{
    clip_vertex_table table = {0};
    clip_vertex_slot small[4] = {{0}}, medium[8] = {{0}}, big[1024] = {{0}};
    CHECK(!clip_vertex_claim(&table, 0));
    CHECK(clip_vertex_rehash(&table, small, 4));

    /* Force a hash collision, including a valid zero border ID. */
    clip_vertex_slot *first = clip_vertex_probe(table, 1);
    uint32_t key = 2;
    while (clip_vertex_probe(table, key) != first && key < 1024) ++key;
    CHECK(key < 1024);
    CHECK(clip_vertex_claim(&table, 0) == first && first->border == -1);
    first->border = 0;
    clip_vertex_slot *second = clip_vertex_claim(&table, key - 1);
    CHECK(second && second != first && second->border == -1);
    second->border = 7;
    CHECK(clip_vertex_claim(&table, 0) == first && first->border == 0);
    CHECK(!clip_vertex_claim(&table, UINT32_MAX - 1));
    CHECK(table.count == 2 && table.capacity == 4 && table.slots == small);
    CHECK(!clip_vertex_rehash(&table, medium, 2));
    CHECK(!clip_vertex_rehash(&table, medium, 6));
    CHECK(table.count == 2 && table.capacity == 4 && table.slots == small);
    CHECK(clip_vertex_rehash(&table, medium, 8));
    CHECK(clip_vertex_claim(&table, 0)->border == 0);
    CHECK(clip_vertex_claim(&table, key - 1)->border == 7);
    CHECK(!clip_vertex_claim(&table, UINT32_MAX));
    clip_vertex_slot *last = clip_vertex_claim(&table, UINT32_MAX - 1);
    CHECK(last && last->border == -1);
    last->border = 8;

    CHECK(clip_vertex_rehash(&table, big, 1024));
    for (uint32_t i = 0; i < 509; ++i) {
        clip_vertex_slot *slot = clip_vertex_claim(&table, (i + 1024) * UINT32_C(65537));
        CHECK(slot && slot->border == -1);
        slot->border = (int)i;
    }
    CHECK(!clip_vertex_claim(&table, 1023));
    CHECK(table.count == 512);
    for (uint32_t i = 0; i < 509; ++i) {
        clip_vertex_slot *slot = clip_vertex_claim(&table, (i + 1024) * UINT32_C(65537));
        CHECK(slot && slot->border == (int)i);
    }
    CHECK(clip_vertex_claim(&table, UINT32_MAX - 1)->border == 8);
    CHECK(clip_vertex_claim(&table, 0)->border == 0);
    CHECK(clip_vertex_claim(&table, key - 1)->border == 7);
    return 0;
}
