#include "cdt_cap_scratch.h"
#include "cdt_ring.h"

#include <stdio.h>

#define CHECK(x) do { if (!(x)) { fprintf(stderr, "CDT ring check failed at line %d\n", __LINE__); return 1; } } while (0)

int main(void)
{
    unsigned char storage[8];
    cdt_cap_scratch arena = {storage, sizeof(storage), 0, 0};
    CHECK(cdt_cap_take(&arena, 5, 1, 1) == storage && arena.peak == 5);
    arena.used = 2;
    CHECK(cdt_cap_take(&arena, 1, 1, 1) == storage+2 && arena.used == 3 && arena.peak == 5);
    CHECK(!cdt_cap_take(&arena, 6, 1, 1) && arena.used == 3 && arena.peak == 5);

    cdt_ring ring = {3, 0, 0, 0};
    size_t index = 99, values[3];
    CHECK(!cdt_ring_pop(&ring, &index) && index == 99);
    for (size_t i = 0; i < 3; ++i) {
        CHECK(cdt_ring_push(&ring, &index));
        values[index] = i;
    }
    for (size_t i = 0; i < 1024; ++i) {
        index = 99;
        CHECK(!cdt_ring_push(&ring, &index) && index == 99 && ring.count == 3);
        CHECK(cdt_ring_pop(&ring, &index) && values[index] == i);
        CHECK(cdt_ring_push(&ring, &index));
        values[index] = i + 3;
    }
    for (size_t i = 1024; i < 1027; ++i) CHECK(cdt_ring_pop(&ring, &index) && values[index] == i);
    CHECK(!cdt_ring_pop(&ring, &index) && ring.count == 0);
    puts("CDT ring: wrap, full/empty spans, and arena high-water checks pass");
    return 0;
}
