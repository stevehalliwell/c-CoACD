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
        vector<Plane> moves;
    };

    struct PartChoice
    {
        std::size_t part = 0;
        std::size_t next_move = 0;
        double cost = 0;
    };

    struct SearchState
    {
        vector<PartChoice> parts;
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

    // Owner: one decomposition worker. Nodes and meshes are addressed by index
    // until the search resets. Keep backing capacity between searches.
    struct MctsWorkspace
    {
        vector<SearchNode> nodes;
        vector<SearchPart> parts;
        std::size_t nodes_used = 0;
        std::size_t parts_used = 0;
        SearchState rollout;
        vector<Plane> planes, path, best_path, backtrack;
        Model trial_pos, trial_neg, hull_pos, hull_neg;
        QuickHullWorkspace hull;
    };

    bool FindMctsCut(Model &mesh, Params &params, Plane &cut, ClipScratch &clip, MctsWorkspace &workspace);
}
