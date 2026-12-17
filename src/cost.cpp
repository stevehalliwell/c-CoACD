#include "cost.h"
#include "deps_buffers.h"
#include "merge_score.h"

#include <new>

namespace coacd
{

  constexpr double Pi = 3.14159265;

  deps_score_workspace *ScoreScratch::get_or_create_index()
  {
    if (!index)
    {
      deps_score_workspace *workspace;
      deps_detail::require(deps_score_workspace_create(&workspace));
      index.reset(workspace);
    }
    return index.get();
  }

  double ComputeRv(const Model &tmesh1, const Model &tmesh2, double k)
  {
    double v1, v2;
    v1 = MeshVolume(tmesh1);
    v2 = MeshVolume(tmesh2);

    double d = pow(3 * fabs(v1 - v2) / (4 * Pi), 1.0 / 3) * k;

    return d;
  }

  deps_status MergeScoreScratch::reserve_index(size_t bytes, scratch_arena &arena)
  {
    if (bytes > PTRDIFF_MAX) return DEPS_OUT_OF_MEMORY;
    if (bytes > capacity)
    {
      auto *next = new (std::nothrow) unsigned char[bytes];
      if (!next) return DEPS_OUT_OF_MEMORY;
      index.reset(next);
      capacity = bytes;
    }
    arena = {index.get(), capacity, 0, 0};
    return DEPS_OK;
  }

  static void SampleSurfaces(Model &tmesh1, Model &tmesh2, ScoreSamples &samples, unsigned int resolution)
  {
    auto &[first, second] = samples;
    // The previous query's trees are gone. Retain backing, not samples or face IDs.
    first.points.clear();
    first.faces.clear();
    second.points.clear();
    second.faces.clear();
    tmesh1.ExtractPointSet(first.points, first.faces, resolution);
    tmesh2.ExtractPointSet(second.points, second.faces, resolution);
  }

  double ComputeHCost(Model &tmesh1, Model &tmesh2, ScoreScratch &scratch, double k, unsigned int resolution)
  {
    const double volume = ComputeRv(tmesh1, tmesh2, k);
    SampleSurfaces(tmesh1, tmesh2, scratch.samples, resolution);
    const auto &[first, second] = scratch.samples;
    if (first.points.empty() || second.points.empty()) return max(volume, INF);
    using deps_detail::borrow;
    double score;
    deps_detail::require(deps_sampled_face_distance(
        {borrow(tmesh1.points), borrow(tmesh1.triangles)}, {borrow(first.points), first.faces.data()},
        {borrow(tmesh2.points), borrow(tmesh2.triangles)}, {borrow(second.points), second.faces.data()},
        scratch.get_or_create_index(), &score));
    return max(volume, score);
  }

  double ComputeMergeHCost(Model &tmesh1, Model &tmesh2, MergeScoreScratch &scratch, double k, unsigned int resolution)
  {
    const double volume = ComputeRv(tmesh1, tmesh2, k);
    SampleSurfaces(tmesh1, tmesh2, scratch.samples, resolution);
    const auto &[first, second] = scratch.samples;
    if (first.points.empty() || second.points.empty()) return max(volume, INF);

    merge_score::Layout la, lb;
    deps_detail::require(merge_score::measure(tmesh1.triangles.size(), la));
    deps_detail::require(merge_score::measure(tmesh2.triangles.size(), lb));
    scratch_arena arena;
    deps_detail::require(scratch.reserve_index(max(la.bytes, lb.bytes), arena));
    using deps_detail::borrow;
    double score;
    deps_detail::require(merge_score::distance(
        {borrow(tmesh1.points), borrow(tmesh1.triangles)}, borrow(first.points), la,
        {borrow(tmesh2.points), borrow(tmesh2.triangles)}, borrow(second.points), lb, arena, &score));
    return max(volume, score);
  }

  double MeshDist(const Model &ch1, const Model &ch2)
  {
    double distance;
    deps_detail::require(deps_min_point_distance(deps_detail::borrow(ch1.points), deps_detail::borrow(ch2.points), &distance));
    return distance;
  }
}