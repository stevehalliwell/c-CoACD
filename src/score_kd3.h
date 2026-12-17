#ifndef COACD_SCORE_KD3_H
#define COACD_SCORE_KD3_H

// Local ordered 3D KD tree. See score_kd3.license.txt for provenance.
#include "deps.h"
#include <stdbool.h>
#include <stdint.h>

#ifdef __cplusplus
extern "C" {
#endif

enum { kd_inline_frames = 64 };

typedef struct KdNode {
    double low, high;
    uint32_t split, left, right, axis;
} KdNode;
typedef struct KdBounds { double low[3], high[3]; } KdBounds;
typedef struct KdTree {
    deps_rows points;
    KdNode *nodes;
    uint32_t *ids;
    KdBounds bounds;
    uint32_t root;
} KdTree;
typedef struct KdBuildFrame {
    KdBounds box, left_box;
    double cut;
    uint32_t first, end, split, phase;
} KdBuildFrame;
typedef struct KdSearchFrame {
    double bound, axis_dist[3];
    uint32_t root, first, end;
} KdSearchFrame;
// Builds and queries never use frames concurrently, even with two live trees.
typedef union KdFrame { KdBuildFrame build; KdSearchFrame search; } KdFrame;


bool kd_bytes(size_t n, size_t *bytes);
/* Borrow input and aligned backing. On failure, do not publish out. */
deps_status kd_build(deps_rows points, void *block, size_t capacity, KdFrame *frames, size_t frame_capacity, KdTree *out);
/* Use the frame span that was sufficient to build the tree.
 * For nonzero k and a nonempty tree, p points to three doubles disjoint from results and frames. */
size_t kd_nearest(const KdTree *tree, const double *p, size_t k, size_t *ids, double *squared, KdFrame *frames);

double linear_gate(deps_rows a, deps_rows b);
double score_face_pair(deps_mesh_view a, deps_sample_view sa, const KdTree *first,
                       deps_mesh_view b, deps_sample_view sb, const KdTree *second, KdFrame *frames);

#ifdef __cplusplus
}
#endif
#endif
