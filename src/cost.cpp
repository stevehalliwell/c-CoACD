#include "cost.h"
#include "deps_buffers.h"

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

  double ComputeRv(Model &tmesh1, Model &tmesh2, double k)
  {
    double v1, v2;
    v1 = MeshVolume(tmesh1);
    v2 = MeshVolume(tmesh2);

    double d = pow(3 * fabs(v1 - v2) / (4 * Pi), 1.0 / 3) * k;

    return d;
  }

  static double ComputeHb(Model &tmesh1, Model &tmesh2, ScoreScratch &scratch, unsigned int resolution)
  {
    auto &first = scratch.first;
    auto &second = scratch.second;
    // The previous query's trees are gone. Retain backing, not samples or face IDs.
    first.points.clear();
    first.faces.clear();
    second.points.clear();
    second.faces.clear();
    tmesh1.ExtractPointSet(first.points, first.faces, resolution);
    tmesh2.ExtractPointSet(second.points, second.faces, resolution);
    if (first.points.empty() || second.points.empty()) return INF;
    using deps_detail::borrow;
    double score;
    deps_detail::require(deps_sampled_face_distance(
        {borrow(tmesh1.points), borrow(tmesh1.triangles)}, {borrow(first.points), first.faces.data()},
        {borrow(tmesh2.points), borrow(tmesh2.triangles)}, {borrow(second.points), second.faces.data()},
        scratch.get_or_create_index(), &score));
    return score;
  }
  double ComputeHCost(Model &tmesh1, Model &tmesh2, ScoreScratch &scratch, double k, unsigned int resolution)
  {
    double h1 = ComputeRv(tmesh1, tmesh2, k);
    double h2 = ComputeHb(tmesh1, tmesh2, scratch, resolution);

    return max(h1, h2);
  }

  double MeshDist(const Model &ch1, const Model &ch2, ScoreScratch &scratch)
  {
    double distance;
    deps_detail::require(deps_min_point_distance(deps_detail::borrow(ch1.points), deps_detail::borrow(ch2.points),
                                                 scratch.get_or_create_index(), &distance));
    return distance;
  }
}