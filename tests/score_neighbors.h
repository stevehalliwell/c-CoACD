#ifndef COACD_SCORE_PROBE_H
#define COACD_SCORE_PROBE_H
#include "src/deps.h"

#ifdef __cplusplus
extern "C" {
#endif

typedef struct score_neighbors {
    size_t count;
    size_t ids[10];
    double squared[10];
} score_neighbors;

/* Test-only batch query. k is 1 or 10. One result per query row. */
deps_status score_probe_neighbors(deps_rows points, deps_rows queries, size_t k, score_neighbors *output);

#ifdef __cplusplus
}
#endif
#endif
