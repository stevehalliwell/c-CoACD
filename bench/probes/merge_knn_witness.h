// Experiment 57. Disposable serial cold-benchmark overlay only.
#pragma once
#include <algorithm>
#include <bit>
#include <cmath>
#include <cstdint>
#include <cstdio>
#include <cstdlib>
#include <limits>
#include "../../src/model_obj.h"

namespace coacd::merge_witness {
struct Counts {
    std::size_t queries{}, certified{}, skips{}, updates{}, outside_ten{}, changed{}, disabled_anchors{};
};
inline thread_local Counts counts[2];
inline thread_local bool active = false;
// Default: count and verify, never skip. Timing build defines MERGE_WITNESS_SKIP.
#ifdef MERGE_WITNESS_SKIP
constexpr bool replay = false;
#else
constexpr bool replay = true;
#endif
struct MergeScope {
    MergeScope() { counts[0] = counts[1] = {}; active = true; }
    ~MergeScope() {
        active = false;
        if constexpr (replay) for (int d=0; d<2; ++d) {
            const auto &c = counts[d];
            std::fprintf(stderr, "merge_witness\t%d\t%zu\t%zu\t%zu\t%zu\t%zu\t%zu\t%zu\n", d,
                c.queries, c.certified, c.skips, c.updates, c.outside_ten, c.changed, c.disabled_anchors);
        }
    }
};
struct Anchor {
    vec3d center{};
    double radius2 = 0;
    std::size_t nearest{};
};
inline void remember(Anchor &a, const vec3d &q, const std::size_t *indices, const double *dist2,
                     std::size_t n, Counts &c) {
    a.radius2 = 0;
    if (n == 10 && dist2[0] >= 0 && std::isfinite(dist2[9])) {
        const double outer = std::sqrt(dist2[9]);
        // Unlisted points were at least r10 away; the cached point was r1 away.
        // Their distance advantage can shrink by at most 2*displacement.
        const double scale = std::max({1., outer, std::abs(q[0]), std::abs(q[1]), std::abs(q[2])});
        const double gap = outer - std::sqrt(dist2[0]) - 64*std::numeric_limits<double>::epsilon()*scale;
        if (gap > 0) { a.center=q; a.nearest=indices[0]; a.radius2=(gap*.5)*(gap*.5); }
    }
    if constexpr (replay) if (a.radius2 == 0) ++c.disabled_anchors;
}
// Pass the reference triangle scorer, not an ideal point-to-mesh distance.
template<class FaceDistance>
inline bool predicts(const Anchor &a, const vec3d &q, double cmax, Counts &c, FaceDistance face_distance) {
    if constexpr (replay) ++c.queries;
    if (!(cmax >= 1e-14 && a.radius2 > 0)) return false;
    const double x=q[0]-a.center[0], y=q[1]-a.center[1], z=q[2]-a.center[2];
    if (!(x*x+y*y+z*z < a.radius2)) return false;
    if constexpr (replay) ++c.certified;
    return face_distance(a.nearest) <= std::min(cmax,10.);
}
inline void verify(bool hit, const Anchor &a, const std::size_t *indices, std::size_t n,
                   double before, double after, Counts &c) {
    const bool changed = std::bit_cast<std::uint64_t>(before) != std::bit_cast<std::uint64_t>(after);
    c.updates += changed;
    if (!hit) return;
    ++c.skips;
    c.outside_ten += std::find(indices, indices+n, a.nearest) == indices+n;
    c.changed += changed;
}
}
