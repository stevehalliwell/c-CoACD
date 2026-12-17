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

struct scratch_arena;

namespace coacd
{
    struct ScoreSamples
    {
        struct Surface
        {
            vector<vec3d> points;
            vector<int> faces;
        };
        Surface first, second;
    };

    // Partition scores are independent of the sample and KD backing.
    struct ScoreScratch
    {
        ScoreSamples samples;
        deps_score_workspace *get_or_create_index();

    private:
        struct DestroyIndex
        {
            void operator()(deps_score_workspace *p) const { deps_score_workspace_destroy(p); }
        };
        std::unique_ptr<deps_score_workspace, DestroyIndex> index;
    };

    struct MergeScoreScratch
    {
        ScoreSamples samples;
        // Reserve before borrowing and return a fresh cursor over retained storage.
        deps_status reserve_index(size_t bytes, scratch_arena &arena);

    private:
        std::unique_ptr<unsigned char[]> index;
        size_t capacity = 0;
    };

    double ComputeRv(const Model &tmesh1, const Model &tmesh2, double k);
    double ComputeHCost(Model &tmesh1, Model &tmesh2, ScoreScratch &scratch, double k, unsigned int resolution);
    double ComputeMergeHCost(Model &tmesh1, Model &tmesh2, MergeScoreScratch &scratch, double k, unsigned int resolution);
    double MeshDist(const Model &ch1, const Model &ch2);
}
