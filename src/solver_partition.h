#ifndef COACD_SOLVER_PARTITION_H
#define COACD_SOLVER_PARTITION_H

#include <stdbool.h>
#include <stdint.h>

typedef enum solver_partition_action {
    SOLVER_PARTITION_STOP,
    SOLVER_PARTITION_SEARCH,
    SOLVER_PARTITION_REUSE
} solver_partition_action;

/* One worker outcome. Meshes and persistent cut records stay with the host. */
typedef struct solver_partition_row {
    double score;
    solver_partition_action action;
    bool split;
} solver_partition_row;

static inline solver_partition_action solver_partition_select(double score, double threshold,
                                                              bool has_cut_decision)
{
    if (!(score > threshold)) return SOLVER_PARTITION_STOP;
    return has_cut_decision ? SOLVER_PARTITION_REUSE : SOLVER_PARTITION_SEARCH;
}

/* Fold one row in input order into the caller's four distinct cache fields. */
static inline void solver_partition_account(solver_partition_row row, double threshold,
                                            uint32_t *searched, uint32_t *reused,
                                            double *threshold_begin, double *threshold_end)
{
    *searched += row.action == SOLVER_PARTITION_SEARCH;
    *reused += row.action == SOLVER_PARTITION_REUSE;
    if (row.score > threshold) {
        if (row.score < *threshold_end) *threshold_end = row.score;
    } else if (row.score > *threshold_begin) {
        *threshold_begin = row.score;
    }
}

#endif
