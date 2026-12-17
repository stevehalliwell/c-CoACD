// Test-only access to the production ordered KD tree. Never linked to the solver.
#include "score_neighbors.h"
#include "src/score_kd3.h"
#include <new>

extern "C" deps_status score_probe_neighbors(deps_rows points, deps_rows queries, size_t k, score_neighbors *output)
{
    size_t bytes;
    if (!kd_bytes(points.count, &bytes)) return DEPS_OUT_OF_MEMORY;
    auto *block = new (std::nothrow) unsigned char[bytes];
    if (!block) return DEPS_OUT_OF_MEMORY;
    KdFrame frames[kd_inline_frames];
    KdTree tree;
    const auto result = kd_build(points, block, bytes, frames, kd_inline_frames, &tree);
    if (result == DEPS_OK) {
        for (size_t i = 0; i < queries.count; ++i) {
            auto &out = output[i];
            const auto *q = reinterpret_cast<const double *>(static_cast<const unsigned char *>(queries.data) + i * queries.stride);
            out.count = kd_nearest(&tree, q, k, out.ids, out.squared, frames);
        }
    }
    delete[] block;
    return result;
}
