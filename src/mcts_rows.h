#pragma once

#include <algorithm>
#include <array>
#include <cassert>
#include <cmath>
#include <cstddef>
#include <limits>
#include <span>

namespace coacd
{
    constexpr std::size_t NoSearchNode = std::numeric_limits<std::size_t>::max();

    // Backtracking payload only. Geometry stays with the host Plane.
    struct SearchPlane
    {
        double a, b, c, d;
        bool pFlag;
        std::array<double, 3> p0, p1, p2;
    };

    struct PartChoice
    {
        std::size_t part = 0;
        double cost = 0;
    };

    struct SearchState
    {
        std::size_t first_choice = 0, choice_count = 0;
        SearchPlane plane{};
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
        double quality = std::numeric_limits<double>::max();
    };

    namespace mcts_rows
    {
        // Borrow live rows only. The host discards views before growing or rewinding backing.
        struct TreeView
        {
            std::span<const SearchNode> nodes;
            std::span<const PartChoice> choices;
        };

        struct RolloutState
        {
            std::size_t worst;
            int depth;
            double cost;
        };

        inline std::span<const PartChoice> Choices(std::span<const PartChoice> rows, const SearchState &state)
        {
            assert(state.first_choice <= rows.size() && state.choice_count <= rows.size() - state.first_choice);
            return rows.subspan(state.first_choice, state.choice_count);
        }

        inline std::size_t WorstPart(TreeView tree, std::size_t at)
        {
            assert(at < tree.nodes.size());
            const auto &state = tree.nodes[at].state;
            const auto rows = Choices(tree.choices, state);
            assert(state.worst < rows.size());
            return rows[state.worst].part;
        }

        // Child is a fresh row already appended by the host.
        inline void LinkNode(std::span<SearchNode> rows, std::size_t child, std::size_t parent)
        {
            assert(child < rows.size() && (parent == NoSearchNode || parent < child));
            rows[child].parent = parent;
            if (parent == NoSearchNode) return;

            auto &p = rows[parent];
            if (p.last_child == NoSearchNode)
                p.first_child = child;
            else
            {
                assert(p.last_child < child);
                rows[p.last_child].next_sibling = child;
            }
            p.last_child = child;
            ++p.child_count;
        }

        inline std::size_t BestChild(std::span<const SearchNode> rows, std::size_t parent, bool explore,
                                     double initial_cost)
        {
            assert(parent < rows.size());
            const auto &node = rows[parent];
            std::size_t best = NoSearchNode;
            double best_score = std::numeric_limits<double>::max();
            for (std::size_t i = node.first_child; i != NoSearchNode; i = rows[i].next_sibling)
            {
                assert(i < rows.size());
                const auto &child = rows[i];
                const double C = explore ? initial_cost / std::sqrt(2.0) : 0.0;
                const double left = child.quality;
                const double right = 2.0 * std::log(static_cast<double>(node.visits)) / child.visits;
                const double score = left - C * std::sqrt(right);
                if (score < best_score)
                {
                    best_score = score;
                    best = i;
                }
            }
            return best;
        }

        // Source and destination must not overlap. Short destination leaves rows untouched.
        inline bool SplitChoices(std::span<const PartChoice> source, std::size_t worst, PartChoice pos,
                                 PartChoice neg, std::span<PartChoice> destination)
        {
            assert(worst < source.size());
            if (destination.size() <= source.size()) return false;

            std::size_t count = 0;
            for (std::size_t i = 0; i < source.size(); ++i)
                if (i != worst)
                    destination[count++] = source[i];
            destination[count++] = pos;
            destination[count] = neg;
            return true;
        }

        // Move survivors left; the host drops the final row after return.
        inline void EraseChoice(std::span<PartChoice> rows, std::size_t at)
        {
            assert(at < rows.size());
            std::move(rows.begin() + at + 1, rows.end(), rows.begin() + at);
        }

        inline double WorstCost(std::span<const PartChoice> rows, std::size_t &worst)
        {
            double cost = 0;
            for (std::size_t i = 0; i < rows.size(); ++i)
                if (rows[i].cost > cost)
                {
                    cost = rows[i].cost;
                    worst = i;
                }
            return cost;
        }

        inline void AdvanceRollout(std::span<const PartChoice> rows, RolloutState &state)
        {
            state.cost += WorstCost(rows, state.worst);
            ++state.depth;
        }

        inline std::size_t RefinementWorst(std::span<const PartChoice> rows, double total)
        {
            // The last score above the prior total wins, not the maximum.
            std::size_t worst = 0;
            for (std::size_t i = 1; i < rows.size(); ++i)
                if (rows[i].cost > total) worst = i;
            return worst;
        }
    }
}
