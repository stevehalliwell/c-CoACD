#include "deps_score_faces.h"
#include "score_kd3.h"

#ifdef COACD_PROFILE_SCORE_GATES
#include "../bench/probes/score_gate_capture.h"
#endif

struct deps_score_workspace
{
    unsigned char *trees;
    size_t tree_bytes;
    coacd::score_detail::KdFrame *frames;
    size_t frame_count;
};

namespace coacd::score_detail
{
    static void release(deps_score_workspace &scratch)
    {
        delete[] scratch.trees;
        delete[] scratch.frames;
        scratch = {};
    }

    static deps_status score_faces(deps_mesh_view a, deps_sample_view sa, deps_mesh_view b, deps_sample_view sb,
                                   deps_score_workspace &scratch, double *distance)
    {
        size_t bytes_a, bytes_b;
        if (!kd_bytes(sa.points.count, &bytes_a) || !kd_bytes(sb.points.count, &bytes_b) || bytes_a > PTRDIFF_MAX - bytes_b)
            return DEPS_OUT_OF_MEMORY;
        if (scratch.tree_bytes < bytes_a + bytes_b) {
            auto *next = new (std::nothrow) unsigned char[bytes_a + bytes_b];
            if (!next) return DEPS_OUT_OF_MEMORY;
            delete[] scratch.trees;
            scratch.trees = next;
            scratch.tree_bytes = bytes_a + bytes_b;
        }

        KdFrame inline_frames[kd_inline_frames];
        KdFrame *frames;
        KdTree first, second;
        for (;;) {
            const auto count = scratch.frames ? scratch.frame_count : kd_inline_frames;
            frames = scratch.frames ? scratch.frames : inline_frames;
            auto status = kd_build(sa.points, scratch.trees, bytes_a, frames, count, &first);
            if (status == DEPS_OK)
                status = kd_build(sb.points, scratch.trees + bytes_a, bytes_b, frames, count, &second);
            if (status == DEPS_OK) break;
            if (status != DEPS_OUT_OF_MEMORY) return status;

            // Tree backing is already sized. Only the explicit DFS stack can
            // run out here. Allocate before any query borrows live frames.
            const auto limit = std::min(std::max(sa.points.count, sb.points.count), size_t(PTRDIFF_MAX) / sizeof(KdFrame));
            if (count >= limit) return DEPS_OUT_OF_MEMORY;
            const auto next_count = count + std::min(count, limit - count);
            auto *next = new (std::nothrow) KdFrame[next_count];
            if (!next) return DEPS_OUT_OF_MEMORY;
            delete[] scratch.frames;
            scratch.frames = next;
            scratch.frame_count = next_count;
        }

        const auto query_a = [&](const double *q, size_t k, size_t *ids, double *sq) { return kd_nearest(&first, q, k, ids, sq, frames); };
        const auto query_b = [&](const double *q, size_t k, size_t *ids, double *sq) { return kd_nearest(&second, q, k, ids, sq, frames); };
        const double cmax = FacePass(sb.points, query_a, a, sa.faces, 0);
        *distance = FacePass(sa.points, query_b, b, sb.faces, cmax);
        return DEPS_OK;
    }
}

extern "C" deps_status deps_score_workspace_create(deps_score_workspace **out)
{
    auto *workspace = new (std::nothrow) deps_score_workspace{};
    if (!workspace) return DEPS_OUT_OF_MEMORY;
    *out = workspace;
    return DEPS_OK;
}

extern "C" void deps_score_workspace_destroy(deps_score_workspace *workspace)
{
    if (workspace) coacd::score_detail::release(*workspace);
    delete workspace;
}

extern "C" deps_status deps_min_point_distance(deps_rows a, deps_rows b, double *distance)
{
    // Median captured pair: 45 and 67 vertices. Linear scan won the median
    // in all 12 real-pair replay groups; the old tree won only 2 of 72 group
    // rounds. Only 22 of 16,915 calls had a side above 256 vertices.
    *distance = coacd::score_detail::linear_gate(a, b);
#ifdef COACD_PROFILE_SCORE_GATES
    coacd::gate_capture::record(a, b, *distance);
#endif
    return DEPS_OK;
}

extern "C" deps_status deps_sampled_face_distance(deps_mesh_view a, deps_sample_view sa,
                                                  deps_mesh_view b, deps_sample_view sb,
                                                  deps_score_workspace *workspace, double *distance)
{
    if (!sa.points.count || !sb.points.count) {
        *distance = coacd::INF;
        return DEPS_OK;
    }
    deps_score_workspace local{};
    const auto status = coacd::score_detail::score_faces(a, sa, b, sb, workspace ? *workspace : local, distance);
    coacd::score_detail::release(local);
    return status;
}
