#pragma once

#include "clip.h"
#include "hull_workspace.h"
#include "mcts_rows.h"

namespace coacd
{

    struct SearchPart
    {
        Model mesh;
        std::size_t first_move = 0, move_count = 0;
    };

    // One per worker. Node choice slices and child meshes use indices, not
    // addresses. The input mesh is borrowed for the search, never pooled.
    struct MctsWorkspace
    {
        vector<SearchNode> nodes;
        vector<SearchPart> parts;
        vector<PartChoice> choices;
        vector<PartChoice> path_parts; // Rollouts and refinement probes do not overlap.
        std::size_t parts_used = 0;
        vector<Plane> moves, planes, path, best_path, backtrack;
        Model trial_pos, trial_neg, hull_pos, hull_neg;
        QuickHullWorkspace hull;
    };

    inline HullScratch &MctsOrderedHullScratch(MctsWorkspace &workspace) { return workspace.hull.ordered; }
    bool FindMctsCut(const Model &mesh, const Params &params, Plane &cut, ClipScratch &clip, MctsWorkspace &workspace);
}
