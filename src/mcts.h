#pragma once

#include "clip.h"
#include "hull_workspace.h"
#include <limits>

namespace coacd
{
    constexpr std::size_t NoSearchNode = std::numeric_limits<std::size_t>::max();

    struct SearchPart
    {
        Model mesh;
        std::size_t first_move = 0, move_count = 0;
    };

    struct PartChoice
    {
        std::size_t part = 0;
        std::size_t next_move = 0;
        double cost = 0;
    };

    struct SearchState
    {
        std::size_t first_choice = 0, choice_count = 0;
        Plane plane{};
        std::size_t worst = 0;
        int depth = 0;
        double cost = 0;
    };

    struct SearchNode
    {
        SearchState state;
        std::size_t parent = NoSearchNode;
        std::size_t first_child = NoSearchNode;
        std::size_t last_child = NoSearchNode;
        std::size_t next_sibling = NoSearchNode;
        std::size_t child_count = 0;
        int visits = 0;
        double quality = INF;
    };

    struct PathPart
    {
        std::size_t part;
        double score;
    };

    // One per worker. Node choice slices and child meshes use indices, not
    // addresses. The input mesh is borrowed for the search, never pooled.
    struct MctsWorkspace
    {
        vector<SearchNode> nodes;
        vector<SearchPart> parts;
        vector<PartChoice> choices, rollout_choices;
        vector<PathPart> refine_parts;
        std::size_t parts_used = 0;
        vector<Plane> moves, planes, path, best_path, backtrack;
        Model trial_pos, trial_neg, hull_pos, hull_neg;
        QuickHullWorkspace hull;
    };

    inline HullScratch &MctsOrderedHullScratch(MctsWorkspace &workspace) { return workspace.hull.ordered; }
    bool FindMctsCut(const Model &mesh, const Params &params, Plane &cut, ClipScratch &clip, MctsWorkspace &workspace);
}
