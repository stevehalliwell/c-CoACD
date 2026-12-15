#include "cost.h"
#include "hausdorff.h"

namespace coacd
{

  constexpr double Pi = 3.14159265;

  double ComputeRv(Model &tmesh1, Model &tmesh2, double k, double epsilon)
  {
    double v1, v2;
    v1 = MeshVolume(tmesh1);
    v2 = MeshVolume(tmesh2);

    double d = pow(3 * fabs(v1 - v2) / (4 * Pi), 1.0 / 3) * k;

    return d;
  }

  double ComputeRv(Model &cvx1, Model &cvx2, Model &cvxCH, double k, double epsilon)
  {
    double v1, v2, v3;

    v1 = MeshVolume(cvx1);
    v2 = MeshVolume(cvx2);
    v3 = MeshVolume(cvxCH);

    double d = pow(3 * fabs(v1 + v2 - v3) / (4 * Pi), 1.0 / 3) * k;

    return d;
  }

  static double ComputeHb(Model &tmesh1, Model &tmesh2, ScoreScratch &scratch, unsigned int resolution, unsigned int seed)
  {
    auto &first = scratch.first;
    auto &second = scratch.second;
    // The previous query's trees are gone. Retain backing, not samples or face IDs.
    first.points.clear();
    first.faces.clear();
    second.points.clear();
    second.faces.clear();
    tmesh1.ExtractPointSet(first.points, first.faces, seed, resolution, 1);
    tmesh2.ExtractPointSet(second.points, second.faces, seed, resolution, 1);
    if (!((int)first.points.size() > 0 && (int)second.points.size() > 0))
      return INF;
    return face_hausdorff_distance(tmesh1, tmesh2, scratch);
  }
  double ComputeHb(Model &cvx1, Model &cvx2, Model &cvxCH, unsigned int resolution, unsigned int seed)
  {
    if (cvx1.points.size() + cvx2.points.size() == cvxCH.points.size())
      return 0.0;
    Model cvx;
    ScoreScratch scratch{};
    MergeMesh(cvx1, cvx2, cvx);
    ExtractPointSet(cvx1, cvx2, scratch.first.points, scratch.first.faces, seed, resolution);
    cvxCH.ExtractPointSet(scratch.second.points, scratch.second.faces, seed, resolution, 1);
    if (!((int)scratch.first.points.size() > 0 && (int)scratch.second.points.size() > 0))
      return INF;
    return face_hausdorff_distance(cvx, cvxCH, scratch);
  }

  double ComputeHCost(Model &tmesh1, Model &tmesh2, ScoreScratch &scratch, double k, unsigned int resolution, unsigned int seed, double epsilon, bool)
  {
    double h1 = ComputeRv(tmesh1, tmesh2, k, epsilon);
    double h2 = ComputeHb(tmesh1, tmesh2, scratch, resolution, seed);

    return max(h1, h2);
  }

  double ComputeHCost(Model &cvx1, Model &cvx2, Model &cvxCH, double k, unsigned int resolution, unsigned int seed, double epsilon)
  {
    double h1 = ComputeRv(cvx1, cvx2, cvxCH, k, epsilon);
    double h2 = ComputeHb(cvx1, cvx2, cvxCH, resolution + 2000, seed);

    return max(h1, h2);
  }

  double MeshDist(const Model &ch1, const Model &ch2, ScoreScratch &scratch)
  {
    const auto &XA = ch1.points;
    int nA = XA.size();
    auto &cloudB = scratch.second.cloud;
    vec2PointCloud(cloudB, ch2.points);

    typedef KDTreeSingleIndexAdaptor<
        L2_Simple_Adaptor<double, PointCloud<double>>,
        PointCloud<double>,
        3 /* dim */
        >
        my_kd_tree_t;

    auto node_arena = scratch.nodes.begin();
    my_kd_tree_t indexB(3 /*dim*/, cloudB, KDTreeSingleIndexAdaptorParams(10 /* max leaf */));
    indexB.pool.borrow_blocks(node_arena);
    indexB.buildIndex();
    scratch.nodes.record(indexB.pool.allocatedMemory);

    double minDist = INF;
    for (int i = 0; i < nA; i++)
    {
      double query_pt[3] = {XA[i][0], XA[i][1], XA[i][2]};
      size_t ret_index = 0;
      double out_dist_sqr = 0;
      indexB.knnSearch(query_pt, 1, &ret_index, &out_dist_sqr);
      double dist = sqrt(out_dist_sqr);
      minDist = min(minDist, dist);
    }

    return minDist;
  }
}