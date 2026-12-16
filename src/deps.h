#ifndef COACD_DEPS_H
#define COACD_DEPS_H

#include <stddef.h>

#ifdef __cplusplus
#if defined(__GNUC__) && !defined(_WIN32)
#pragma GCC visibility push(hidden)
#endif
extern "C" {
#endif

typedef enum deps_status {
    DEPS_OK,
    DEPS_NO_RESULT, /* Dependency declined the input or produced no usable output. */
    DEPS_OUT_OF_MEMORY,
    DEPS_ERROR
} deps_status;

/* Borrowed, aligned rows. Each row begins with the stated scalar fields. */
typedef struct deps_rows {
    const void *data;
    size_t count;
    size_t stride; /* bytes between rows */
} deps_rows;

typedef struct deps_xy {
    double x, y;
} deps_xy;

typedef struct deps_edge {
    int first, second;
} deps_edge;

typedef struct deps_mesh_view {
    deps_rows points;    /* three doubles per row */
    deps_rows triangles; /* three zero-based ints per row */
} deps_mesh_view;

typedef struct deps_sample_view {
    deps_rows points; /* three doubles per row */
    const int *faces; /* one valid triangle index per point */
} deps_sample_view;

/* Caller-owned packed rows. Size must not exceed capacity. Supply writable
   storage for capacity rows, or a grow callback that preserves existing rows
   and returns storage for the requested row count.
   A null return means no space. The callback must not throw. Output may be
   partial on failure; the caller still owns it. No input may alias the output. */
typedef struct deps_output {
    void *data;
    size_t size;
    size_t capacity;
    void *context;
    void *(*grow)(void *context, size_t capacity);
} deps_output;

typedef struct deps_quickhull_workspace deps_quickhull_workspace;
typedef struct deps_score_workspace deps_score_workspace;

/* Own one workspace per worker; reuse it for sequential calls. Create writes
   a new handle only on success. Destroy accepts NULL. */
deps_status deps_quickhull_workspace_create(deps_quickhull_workspace **out);
void deps_quickhull_workspace_destroy(deps_quickhull_workspace *workspace);
deps_status deps_score_workspace_create(deps_score_workspace **out);
void deps_score_workspace_destroy(deps_score_workspace *workspace);

/* Ordered XY and one-based edges in; one-based int triples out. Triples can
   reference vertices inserted by CDT beyond the input point count. */
deps_status deps_cdt_cap(const deps_xy *xy, size_t point_count,
                         const deps_edge *edges, size_t edge_count, deps_output *triangles);

/* Hull builders append XYZ (three doubles) and triangles (three ints).
   Triangle indices are local to this hull, not offset by the output prefix. */

/* Local unshrunk hull. Round XYZ to float and quantize each axis with nonzero
   span to an integer grid with step about axis span / 10216. Reconstruct
   output vertices from that grid. Borrow one caller-owned scratch span
   aligned to deps_local_hull_scratch_alignment(). Scratch, inputs, and
   outputs must not overlap. Use fixed output capacity; never call grow.
   Empty input needs no scratch. Insufficient scratch or output returns
   DEPS_OUT_OF_MEMORY. On failure leave outputs and scratch_used unchanged.
   On success report peak bytes used if scratch_used is non-null. */
size_t deps_local_hull_scratch_alignment(void);
deps_status deps_local_hull(deps_rows xyz, void *scratch, size_t scratch_bytes,
                           deps_output *points, deps_output *triangles, size_t *scratch_used);

typedef struct deps_hull_counts {
    size_t points, triangles;
} deps_hull_counts;

/* Nonempty input only. On success prepare publishes exact counts and keeps
   the hull in scratch; the caller can release the input on return. On failure
   counts and scratch_used are unchanged; do not emit after failed prepare.
   After success, emit once from the same unmodified address (at least
   scratch_used bytes), or discard. A failed emit leaves outputs and the prepared hull unchanged.
   Neither call grows scratch or output. */
deps_status deps_local_hull_prepare(deps_rows xyz, void *scratch, size_t scratch_bytes,
                                   deps_hull_counts *counts, size_t *scratch_used);
deps_status deps_local_hull_emit(void *scratch, size_t scratch_bytes,
                                deps_output *points, deps_output *triangles);

/* QuickHull: round input to float without a separate grid. The default
   outside-face tolerance is 1e-4 times the largest absolute input coordinate,
   so it can omit points just outside a face. Output widens selected float
   points to double.
   A null workspace uses call-local scratch; a non-null one is worker-owned. */
deps_status deps_quickhull(deps_rows xyz, deps_quickhull_workspace *workspace,
                          deps_output *points, deps_output *triangles);

/* Experimental; link the static library with -Dexperimental-hulls=true.
   Box3D uses float XYZ and collision-specific thickness/topology limits.
   Qhull uses double XYZ and triangulates without perturbing input.
   convhull_3d triangulates perturbed doubles, but emits original coordinates.
   These builders do not promise baseline order or enclosure of every point. */
deps_status deps_box3d_hull(deps_rows xyz, deps_output *points, deps_output *triangles);
deps_status deps_qhull_hull(deps_rows xyz, deps_output *points, deps_output *triangles);
deps_status deps_convhull_hull(deps_rows xyz, deps_output *points, deps_output *triangles);

/* Borrow all inputs until return. No dataset or arena storage escapes.
   Null workspace uses call-local scratch. Empty source returns DBL_MAX;
   empty target with a nonempty source returns sqrt(DBL_MAX). The sampled
   score returns DBL_MAX if either sample span is empty. */
deps_status deps_min_point_distance(deps_rows a, deps_rows b, double *distance);
deps_status deps_sampled_face_distance(deps_mesh_view a, deps_sample_view samples_a,
                                     deps_mesh_view b, deps_sample_view samples_b,
                                     deps_score_workspace *workspace, double *distance);

/* Inline the common Sobol lookup. Only indices outside the table call the
   direct evaluator. These two symbols are private to this inline function. */
typedef struct deps_sobol_table {
    float points[1024][2];
} deps_sobol_table;
extern const deps_sobol_table deps_sobol_prefix;
deps_status deps_sobol_tail(unsigned index, float point[2]);

/* Clamp negative seeds to zero. On success, write two floats and advance
   the seed. At the end of the sequence, leave both arguments unchanged. */
static inline deps_status deps_sobol_next(int *seed, float point[2])
{
    const unsigned index = *seed < 0 ? 0u : (unsigned)*seed;
    if (index < sizeof(deps_sobol_prefix.points) / sizeof(deps_sobol_prefix.points[0])) {
        point[0] = deps_sobol_prefix.points[index][0];
        point[1] = deps_sobol_prefix.points[index][1];
    } else {
        const deps_status result = deps_sobol_tail(index, point);
        if (result != DEPS_OK) return result;
    }
    *seed = (int)(index + 1);
    return DEPS_OK;
}

#ifdef __cplusplus
}
#if defined(__GNUC__) && !defined(_WIN32)
#pragma GCC visibility pop
#endif
#endif

#endif
