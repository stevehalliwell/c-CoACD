#ifndef COACD_C_H
#define COACD_C_H

#include <stddef.h>
#include <stdint.h>
#include "coacd_export.h"

#ifdef __cplusplus
extern "C" {
#endif

enum {
    COACD_C_PREPROCESS_AUTO = 0,
    COACD_C_PREPROCESS_ON = 1,
    COACD_C_PREPROCESS_OFF = 2
};
enum {
    COACD_C_CUT_X = 1,
    COACD_C_CUT_Y = 2,
    COACD_C_CUT_Z = 4,
    COACD_C_CUT_AUTO = COACD_C_CUT_X | COACD_C_CUT_Y | COACD_C_CUT_Z
};

typedef struct coacd_c_settings {
    double threshold;       /* Normalized concavity, in (0, 1]. */
    int32_t max_hulls;      /* At least 1. */
    int32_t max_vertices;   /* Per hull, at least 4. */
    int32_t preprocess;     /* COACD_C_PREPROCESS_*; ON requires a preprocessing build. */
    int32_t prep_resolution; /* 5 through 1000. */
    uint32_t cut_axes;      /* Nonempty mask of asset-space cut-plane normal axes. */
    uint32_t seed;
} coacd_c_settings;

typedef struct coacd_c_hull {
    size_t first_point; /* Point index, not a float offset. */
    size_t point_count;
} coacd_c_hull;

typedef struct coacd_c_result {
    coacd_c_hull *hulls;
    size_t hull_capacity;
    float *xyz;          /* Packed XYZ triples in asset space. */
    size_t point_capacity; /* Capacity in points, not floats. */
    size_t hull_count;    /* Written only on success. */
    size_t point_count;   /* Written only on success. */
} coacd_c_result;

/* Defaults: threshold 0.12, 8 hulls, 32 vertices per hull, automatic
   preprocessing at resolution 50, automatic axes, seed 0. */
COACD_API coacd_c_settings coacd_c_defaults(void);

/* Synchronous decomposition of a welded, consistently wound triangle mesh.
   OFF or builds without OpenVDB require a closed, non-self-intersecting
   manifold. With OpenVDB, AUTO repairs geometry that fails qualification;
   ON forces remeshing. The repaired geometry must also pass qualification.
   Borrow xyz (3 floats per point) and indices (index_count scalar indices in
   triples) for this call. All input and output storage must be nonoverlapping.
   Supply hulls and xyz buffers via result. max_hulls hull slots and
   max_hulls * max_vertices point slots suffice for any successful output.
   No output faces are returned. The caller owns the buffers; CoACD still
   allocates internally. Serialize calls. Use trusted meshes; this is not
   a sandbox or a cancellable call.

   Returns NULL on success or a static error string. On error, including
   insufficient capacity, result and both output buffers remain unchanged. */
COACD_API const char *coacd_c_generate(const coacd_c_settings *settings,
                                      const float *xyz, size_t point_count,
                                      const uint32_t *indices, size_t index_count,
                                      coacd_c_result *result);

enum {
    COACD_C_APPROX_HULL = 0,
    COACD_C_APPROX_BOX = 1
};
enum {
    COACD_C_RUN_REAL_METRIC = 1,
    COACD_C_RUN_MERGE = 2,
    COACD_C_RUN_DECIMATE = 4,
    COACD_C_RUN_EXTRUDE = 8
};

typedef struct coacd_c_search_config {
    double volume_weight;      /* Finite and nonnegative. */
    int32_t sample_resolution; /* Positive. */
    int32_t mcts_nodes;         /* Positive. */
    int32_t mcts_iterations;    /* Positive. */
    int32_t mcts_depth;         /* Positive. */
    int32_t approximation;      /* COACD_C_APPROX_* */
    uint32_t cut_axes;           /* COACD_C_CUT_* mask; PCA requires AUTO. */
    uint32_t seed;
    int32_t pca;                /* 0 or 1. */
} coacd_c_search_config;

typedef struct coacd_c_config {
    coacd_c_search_config search;
    int32_t preprocess;         /* COACD_C_PREPROCESS_* */
    int32_t prep_resolution;    /* 5 through 1000. */
} coacd_c_config;

typedef struct coacd_c_run_params {
    double threshold;       /* (0, 1] normalized; positive in meters with REAL_METRIC. */
    double extrude_margin;  /* Finite, nonnegative, in normalized units. */
    int32_t max_hulls;      /* Merge target; -1 or 0 means no cap. */
    int32_t max_vertices;   /* Decimation target, at least 4 when enabled.
                               BOX emits 8 vertices per nonempty box, even at a lower target. */
    uint32_t flags;         /* COACD_C_RUN_* bitmask. */
} coacd_c_run_params;

typedef struct coacd_c_context coacd_c_context;

typedef struct coacd_c_cache_stats {
    uint32_t searched;    /* New cut searches in this call. */
    uint32_t reused;      /* Cached cut decisions used; excludes score-only hits. */
    uint32_t partition_ms;
    uint32_t finalize_ms;
} coacd_c_cache_stats;

/* Defaults match coacd_c_generate, including seed 0. */
COACD_API coacd_c_config coacd_c_config_defaults(void);
COACD_API coacd_c_run_params coacd_c_run_defaults(void);

/* Prepare one mesh and bind a search profile. Same input mesh contract as
   coacd_c_generate. Copies needed inputs; writes *out_context on success only.
   Forced repair is unsupported in the Zig build. */
COACD_API const char *coacd_c_context_create(const coacd_c_config *config,
                                            const float *xyz, size_t point_count,
                                            const uint32_t *indices, size_t index_count,
                                            coacd_c_context **out_context);

/* Copy prepared geometry into a new, independently owned context with an empty
   scored-cut cache. search may be NULL to copy the current profile. Does not
   repeat normalization or manifold qualification. Writes on success only. */
COACD_API const char *coacd_c_context_clone(const coacd_c_context *source,
                                           const coacd_c_search_config *search,
                                           coacd_c_context **out_context);

/* Vary run options without invalidating existing scored cuts. No final hulls
   are retained. Missing cuts run normally, including when the cache is full.
   Output capacity is separate from solver targets: no-merge, no-decimation, or
   extrusion can leave more hulls/vertices than the corresponding target.

   Returns NULL or a static error. Result, buffers, and optional stats are
   written on success only. None may overlap. Errors may change cached cuts.
   Calls can allocate. Serialize all calls, including clone and destroy. */
COACD_API const char *coacd_c_context_run(coacd_c_context *context,
                                         const coacd_c_run_params *params,
                                         coacd_c_result *result,
                                         coacd_c_cache_stats *stats);

/* Release library-owned storage with the library that created it. NULL is allowed. */
COACD_API void coacd_c_context_destroy(coacd_c_context *context);

#ifdef __cplusplus
}
#endif
#endif
