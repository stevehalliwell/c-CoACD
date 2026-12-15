#pragma once
#include <iostream>
#include <string>
#include <fstream>
#include <vector>
#include <memory>

#include <math.h>
#include <limits>
#include <typeinfo>
#include <algorithm>
#include <assert.h>

#include "deps.h"
#include "model_obj.h"

namespace coacd
{
    // No scores, cache entries, or output meshes alias this backing.
    struct ScoreScratch
    {
        struct Surface
        {
            vector<vec3d> points;
            vector<int> faces;
        };
        Surface first, second;
        deps_score_workspace *get_or_create_index();

    private:
        struct DestroyIndex
        {
            void operator()(deps_score_workspace *p) const { deps_score_workspace_destroy(p); }
        };
        std::unique_ptr<deps_score_workspace, DestroyIndex> index;
    };

    double ComputeRv(Model &tmesh1, Model &tmesh2, double k);
    double ComputeHCost(Model &tmesh1, Model &tmesh2, ScoreScratch &scratch, double k, unsigned int resolution);
    double MeshDist(const Model &ch1, const Model &ch2, ScoreScratch &scratch);
}
