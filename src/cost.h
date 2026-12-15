#pragma once
#include <iostream>
#include <string>
#include <fstream>
#include <vector>

#include <math.h>
#include <limits>
#include <typeinfo>
#include <algorithm>
#include <assert.h>

#include "model_obj.h"

namespace coacd
{
    // One per scoring worker. No scores, cache entries, or output meshes alias this backing.
    struct ScoreScratch
    {
        struct Surface
        {
            vector<vec3d> points;
            vector<int> faces;
            PointCloud<double> cloud;
        };
        Surface first, second;
    };

    double ComputeRv(Model &tmesh1, Model &tmesh2, double k, double epsilon = 0.0001);
    double ComputeRv(Model &cvx1, Model &cvx2, Model &cvxCH, double k, double epsilon = 0.0001);
    double ComputeHb(Model &cvx1, Model &cvx2, Model &cvxCH, unsigned int resolution, unsigned int seed);
    double ComputeHCost(Model &tmesh1, Model &tmesh2, ScoreScratch &scratch, double k, unsigned int resolution, unsigned int seed = 1235, double epsilon = 0.0001, bool flag = false);
    double ComputeHCost(Model &cvx1, Model &cvx2, Model &cvxCH, double k, unsigned int resolution, unsigned int seed = 1235, double epsilon = 0.0001);
    double MeshDist(const Model &ch1, const Model &ch2, PointCloud<double> &cloud);
}
