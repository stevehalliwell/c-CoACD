#pragma once

#include <iostream>
#include <string>
#include <random>
#include <fstream>
#include <vector>
#include <math.h>
#include <limits>
#include <typeinfo>
#include <algorithm>
#include <assert.h>
#include <regex>
#ifdef _OPENMP
#include <omp.h>
#endif

#include "./io.h"
#include "clip.h"
#include "config.h"
#include "model_obj.h"
#include "cost.h"

namespace coacd
{
  struct CutCache;
  extern thread_local std::mt19937 random_engine;

  void DecimateCH(Model &ch, int tgt_pts, const std::string &apx_mode, HullScratch &hull);
  void DecimateConvexHulls(vector<Model> &cvxs, Params &params, HullScratch &hull);
  void MergeCH(Model &ch1, Model &ch2, Model &ch, Params &params, HullScratch &hull);
  struct OutputRange;
  void MergeConvexHulls(vector<Model> &part_meshes, vector<Model> &cvxs, Params &params, MergeScoreScratch &scratch, HullScratch &hull, double threshold, OutputRange *output);
  void ExtrudeCH(Model &ch, Plane overlap_plane, Params &params, HullScratch &hull, double margin = 0.01);
  void ExtrudeConvexHulls(vector<Model> &cvxs, Params &params, HullScratch &hull, double eps = 1e-4);
      // Consumes mesh storage; fills parts in decomposition order.
      void Compute(Model &&mesh, Params &params, CutCache *cuts, vector<Model> &parts);
  enum class MeshQualification { pass, topology, self_intersection };
  MeshQualification QualifyMesh(Model &input);
  inline bool IsManifold(Model &input) { return QualifyMesh(input) == MeshQualification::pass; }

  inline int32_t FindMinimumElement(const vector<double> &d, double *const m, const int32_t begin, const int32_t end)
  {
    int32_t idx = -1;
    double min = (std::numeric_limits<double>::max)();
    for (size_t i = begin; i < size_t(end); ++i)
    {
      if (d[i] < min)
      {
        idx = i;
        min = d[i];
      }
    }

    *m = min;
    return idx;
  }
}