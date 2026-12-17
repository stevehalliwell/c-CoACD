#include "scratch_arena.h"

#include <stdio.h>

#define CHECK(x) do { if (!(x)) { fprintf(stderr, "%s:%d: %s\n", __FILE__, __LINE__, #x); return 1; } } while (0)

int main(void)
{
    unsigned char storage[129];
    scratch_arena arena = {storage + 1, 128, 0, 0};
    unsigned char *p = scratch_take(&arena, 1, 7, 8);
    CHECK(p && (uintptr_t)p % 8 == 0);
    p[0] = 13;
    const size_t mark = arena.used;
    void *second = scratch_take(&arena, 3, 8, 16);
    CHECK(second && (uintptr_t)second % 16 == 0);
    const size_t peak = arena.used;
    CHECK(peak == arena.peak && peak > mark);
    CHECK(!scratch_take(&arena, SIZE_MAX, 2, 8));
    CHECK(!scratch_take(&arena, 5, 1, 3));
    CHECK(!scratch_take(&arena, 0, 1, 1));
    CHECK(!scratch_rewind(&arena, peak + 1));
    CHECK(arena.used == peak && arena.peak == peak);
    CHECK(scratch_rewind(&arena, mark) && arena.peak == peak && p[0] == 13);
    CHECK(scratch_take(&arena, 3, 8, 16) == second);
    return 0;
}
