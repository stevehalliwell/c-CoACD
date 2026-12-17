#include "solver_partition.h"

#include <math.h>
#include <stdio.h>

#define CHECK(condition) do { \
    if (!(condition)) { \
        fprintf(stderr, "line %d: %s\n", __LINE__, #condition); \
        return 1; \
    } \
} while (0)

int main(void)
{
    CHECK(solver_partition_select(0.125, 0.125, true) == SOLVER_PARTITION_STOP);
    CHECK(solver_partition_select(0.125, 0.25, false) == SOLVER_PARTITION_STOP);
    CHECK(solver_partition_select(0.25, 0.125, false) == SOLVER_PARTITION_SEARCH);
    CHECK(solver_partition_select(0.25, 0.125, true) == SOLVER_PARTITION_REUSE);
    CHECK(solver_partition_select(INFINITY, 0.125, false) == SOLVER_PARTITION_SEARCH);
    CHECK(solver_partition_select(NAN, 0.125, true) == SOLVER_PARTITION_STOP);
    CHECK(solver_partition_select(0.25, NAN, true) == SOLVER_PARTITION_STOP);

    const solver_partition_row rows[] = {
        {0.25, SOLVER_PARTITION_REUSE, true},
        {0.0625, SOLVER_PARTITION_STOP, false},
        {0.1875, SOLVER_PARTITION_SEARCH, true},
        {0.125, SOLVER_PARTITION_STOP, false},
        {0.5, SOLVER_PARTITION_SEARCH, false},
        {0.375, SOLVER_PARTITION_REUSE, false},
        {NAN, SOLVER_PARTITION_STOP, false}
    };
    uint32_t searched = 0, reused = 0;
    double begin = 0, end = 2;
    for (size_t i = 0; i < sizeof rows / sizeof *rows; ++i)
        solver_partition_account(rows[i], 0.125, &searched, &reused, &begin, &end);
    CHECK(searched == 2 && reused == 2 && begin == 0.125 && end == 0.1875);

    /* Equal bounds preserve the original value and signed zero. */
    begin = -0.0;
    end = -0.0;
    solver_partition_account((solver_partition_row){0.0, SOLVER_PARTITION_SEARCH, true},
                             -1, &searched, &reused, &begin, &end);
    CHECK(searched == 3 && reused == 2 && end == 0 && signbit(end));
    solver_partition_account((solver_partition_row){0.0, SOLVER_PARTITION_STOP, false},
                             0, &searched, &reused, &begin, &end);
    CHECK(searched == 3 && reused == 2 && begin == 0 && signbit(begin));
    return 0;
}
