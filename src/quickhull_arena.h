#ifndef COACD_QUICKHULL_ARENA_H
#define COACD_QUICKHULL_ARENA_H

#include "deps.h"

#ifdef __cplusplus
extern "C" {
#endif

/* Isolated prototype. Use aligned raw scratch storage (such as a malloc span).
   Input, scratch, and packed output do not alias. No growth callbacks. Empty
   input needs no scratch. On success scratch_used
   gives the minimum span for this input with this layout. On failure nothing
   is published except the status; scratch is disposable. */
size_t quickhull_arena_alignment(void);
deps_status quickhull_arena(deps_rows input, void *scratch, size_t bytes,
                            deps_output *points, deps_output *triangles, size_t *scratch_used);

/* Nonempty input only. Prepare reports exact counts and ends the input
   borrow. Emit from the original unmodified scratch span; keep that entire
   span live even if scratch_used says a smaller span could rebuild the hull.
   Failure leaves counts, scratch_used, and output rows unchanged. */
deps_status quickhull_arena_prepare(deps_rows input, void *scratch, size_t bytes,
                                    deps_hull_counts *counts, size_t *scratch_used);
deps_status quickhull_arena_emit(const void *scratch, deps_output *points, deps_output *triangles);

#ifdef __cplusplus
}
#endif
#endif
