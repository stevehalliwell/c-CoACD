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
   Without preprocessing, supply a closed, non-self-intersecting manifold.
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

#ifdef __cplusplus
}
#endif
#endif
