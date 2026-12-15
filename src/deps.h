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
    DEPS_NO_RESULT, /* CDT insertion failed or QuickHull declined the input. */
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

/* Ordered XY and one-based edges in; one-based int triples out. Triples can
   reference vertices inserted by CDT beyond the input point count. */
deps_status deps_cdt_cap(const deps_xy *xy, size_t point_count,
                         const deps_edge *edges, size_t edge_count, deps_output *triangles);

/* Append ordered XYZ (three doubles) and triangles (three ints). Triangle
   indices are local to this hull, not offset by an existing output prefix.
   A null workspace uses call-local scratch; a non-null one is worker-owned. */
deps_status deps_bullet_hull(deps_rows xyz, deps_output *points, deps_output *triangles);
deps_status deps_quickhull(deps_rows xyz, deps_quickhull_workspace *workspace,
                          deps_output *points, deps_output *triangles);

/* Borrow all inputs until return. No dataset or arena storage escapes.
   Null workspace uses call-local scratch. Empty source returns DBL_MAX;
   empty target with a nonempty source returns sqrt(DBL_MAX). The sampled
   score returns DBL_MAX if either sample span is empty. */
deps_status deps_min_point_distance(deps_rows a, deps_rows b, deps_score_workspace *workspace, double *distance);
deps_status deps_sampled_face_distance(deps_mesh_view a, deps_sample_view samples_a,
                                     deps_mesh_view b, deps_sample_view samples_b,
                                     deps_score_workspace *workspace, double *distance);

#ifdef __cplusplus
}
#if defined(__GNUC__) && !defined(_WIN32)
#pragma GCC visibility pop
#endif
#endif

#endif
