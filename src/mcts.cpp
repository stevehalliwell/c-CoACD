#include <stdint.h>
#include <utility>
#include "mcts.h"
#include "process.h"

namespace coacd
{
    struct ScoredPart
    {
        Model mesh;
        double score;
    };

    static double PathCost(const Model &root, double rv_k, Plane &first_plane, vector<Plane> &path,
                           vector<ScoredPart> &parts, ClipScratch &scratch, QuickHullWorkspace &hull)
    {
        parts.clear();
        size_t worst = 0, step = 0;
        double total = 0;
        do
        {
            const Model &parent = step == 0 ? root : parts[worst].mesh;
            Plane &plane = step == 0 ? first_plane : path[path.size() - 1 - step];
            ScoredPart pos, neg;
            Model pos_hull, neg_hull;
            double area;
            if (!Clip(parent, pos.mesh, neg.mesh, plane, area, scratch)) return INF;
            pos.mesh.ComputeCH(pos_hull, hull);
            neg.mesh.ComputeCH(neg_hull, hull);
            pos.score = ComputeRv(pos.mesh, pos_hull, rv_k);
            neg.score = ComputeRv(neg.mesh, neg_hull, rv_k);

            if (step == 0)
            {
                total = max(pos.score, neg.score);
                if (path.size() <= 1) break;
                worst = pos.score > neg.score ? 0 : 1;
            }
            else
                parts.erase(parts.begin() + worst);

            parts.push_back(std::move(pos));
            parts.push_back(std::move(neg));
            if (step != 0)
            {
                // The last score above the prior total wins, not the maximum.
                worst = 0;
                for (size_t i = 1; i < parts.size(); ++i)
                    if (parts[i].score > total) worst = i;
                total += parts[worst].score;
            }
        } while (++step < path.size());
        return total / path.size();
    }

    static void TernaryMCTS(Model &mesh, const Params &params, Plane &best, vector<Plane> &path,
                            double best_cost, ClipScratch &scratch, QuickHullWorkspace &hull)
    {
        vector<ScoredPart> parts;
        if (path.size() > 1) parts.reserve(path.size() + 1);
        const auto cost = [&](Plane &plane) { return PathCost(mesh, params.rv_k, plane, path, parts, scratch, hull); };
        const double *bbox = mesh.GetBBox();
        for (int axis = 0; axis < 3; ++axis)
        {
            const double normal = axis == 0 ? best.a : axis == 1 ? best.b : best.c;
            if (!(fabs(normal - 1.0) < 1e-4)) continue;
            const double lo = bbox[2 * axis], hi = bbox[2 * axis + 1];
            const double interval = max(0.01, abs(lo - hi) / (double(params.mcts_nodes) + 1));
            double left = max(lo + 0.01, -best.d - interval);
            double right = min(hi - 0.01, -best.d + interval);
            if (left > right) return;
            double offset = 0;
            for (int i = 0; left + 0.0001 < right && i < 10; ++i)
            {
                const double margin = (right - left) / 3.0;
                const double m1 = left + margin, m2 = m1 + margin;
                Plane p1(axis == 0, axis == 1, axis == 2, -m1);
                Plane p2(axis == 0, axis == 1, axis == 2, -m2);
                const double e1 = cost(p1);
                const double e2 = cost(p2);
                if (e1 < e2) { right = m2; offset = m1; }
                else { left = m1; offset = m2; }
            }
            Plane plane(axis == 0, axis == 1, axis == 2, -offset);
            if (cost(plane) < best_cost) best = plane;
        }
    }

    static void ComputeAxesAlignedClippingPlanes(Model &m, int mcts_nodes, vector<Plane> &planes, unsigned cut_axes, bool shuffle = false)
    {
        const double *bbox = m.GetBBox();
        const CutAxis axes[] = {CutX, CutY, CutZ};
        for (int axis = 0; axis < 3; ++axis)
        {
            if (!(cut_axes & axes[axis])) continue;
            const double lower = bbox[2 * axis], upper = bbox[2 * axis + 1];
            const double interval = max(0.01, abs(lower - upper) / (double(mcts_nodes) + 1));
            const double inset = max(0.015, interval);
            for (double i = lower + inset; i <= upper - inset + 1e-6; i += interval)
            {
                planes.emplace_back(axis == 0 ? 1.0 : 0.0, axis == 1 ? 1.0 : 0.0, axis == 2 ? 1.0 : 0.0, -i);
            }
        }

        if (shuffle)
        {
            std::shuffle(planes.begin(), planes.end(), coacd::random_engine);
        }
    }

    static std::size_t ReserveParts(MctsWorkspace &workspace, std::size_t count)
    {
        const std::size_t start = workspace.parts_used;
        if (count > workspace.parts.max_size() - start)
            throw std::length_error("Too many MCTS parts");
        workspace.parts_used += count;
        if (workspace.parts.size() < workspace.parts_used)
            workspace.parts.resize(workspace.parts_used);
        for (std::size_t i = start; i < workspace.parts_used; ++i)
            workspace.parts[i].mesh.Clear();
        return start;
    }

    static void InitPart(SearchPart &part, const Params &params)
    {
        part.moves.clear();
        ComputeAxesAlignedClippingPlanes(part.mesh, params.mcts_nodes, part.moves, params.cut_axes, true);
    }

    static std::size_t AddNode(MctsWorkspace &workspace, std::size_t parent)
    {
        const std::size_t i = workspace.nodes_used++;
        if (i == workspace.nodes.size())
            workspace.nodes.emplace_back();
        auto &node = workspace.nodes[i];
        node.state.parts.clear();
        node.state.plane = Plane{};
        node.state.worst = 0;
        node.state.depth = 0;
        node.state.cost = 0;
        node.parent = parent;
        node.first_child = node.last_child = node.next_sibling = NoSearchNode;
        node.child_count = 0;
        node.visits = 0;
        node.quality = INF;
        if (parent != NoSearchNode)
        {
            auto &p = workspace.nodes[parent];
            if (p.last_child == NoSearchNode)
                p.first_child = i;
            else
                workspace.nodes[p.last_child].next_sibling = i;
            p.last_child = i;
            ++p.child_count;
        }
        return i;
    }

    static double WorstCost(SearchState &state)
    {
        double cost = 0;
        for (std::size_t i = 0; i < state.parts.size(); ++i)
            if (state.parts[i].cost > cost)
            {
                cost = state.parts[i].cost;
                state.worst = i;
            }
        return cost;
    }

    static bool Terminal(const MctsWorkspace &workspace, const SearchState &state, const Params &params)
    {
        return state.depth >= params.mcts_max_depth || workspace.parts[state.parts[state.worst].part].moves.empty();
    }

    static void ScorePair(Model &pos, Model &neg, const Params &params, MctsWorkspace &workspace,
                          double &cost_pos, double &cost_neg)
    {
        pos.ComputeCH(workspace.hull_pos, workspace.hull);
        neg.ComputeCH(workspace.hull_neg, workspace.hull);
        cost_pos = ComputeRv(pos, workspace.hull_pos, params.rv_k);
        cost_neg = ComputeRv(neg, workspace.hull_neg, params.rv_k);
    }

    static std::size_t Expand(MctsWorkspace &workspace, std::size_t parent, const Params &params, ClipScratch &clip)
    {
        const auto child = AddNode(workspace, parent);
        auto &source = workspace.nodes[parent].state;
        auto &target = workspace.nodes[child].state;
        auto &selected = source.parts[source.worst];
        Plane plane = workspace.parts[selected.part].moves[selected.next_move++];
        const auto first = ReserveParts(workspace, 2);
        auto &pos = workspace.parts[first];
        auto &neg = workspace.parts[first + 1];
        double cut_area;
        if (!Clip(workspace.parts[selected.part].mesh, pos.mesh, neg.mesh, plane, cut_area, clip))
        {
            workspace.parts_used = first;
            target.parts = source.parts;
            target.depth = params.mcts_max_depth;
            target.cost = INF;
            return child;
        }

        double cost_pos, cost_neg;
        ScorePair(pos.mesh, neg.mesh, params, workspace, cost_pos, cost_neg);
        InitPart(pos, params);
        InitPart(neg, params);
        for (std::size_t i = 0; i < source.parts.size(); ++i)
            if (i != source.worst)
                target.parts.push_back(source.parts[i]);
        target.parts.push_back({first, 0, cost_pos});
        target.parts.push_back({first + 1, 0, cost_neg});
        target.plane = plane;
        target.cost = source.cost + WorstCost(target);
        target.depth = source.depth + 1;
        return child;
    }

    static std::size_t BestChild(const MctsWorkspace &workspace, std::size_t parent, bool explore, double initial_cost)
    {
        const auto &node = workspace.nodes[parent];
        std::size_t best = NoSearchNode;
        double best_score = INF;
        for (std::size_t i = node.first_child; i != NoSearchNode; i = workspace.nodes[i].next_sibling)
        {
            const auto &child = workspace.nodes[i];
            const double C = explore ? initial_cost / sqrt(2.0) : 0.0;
            const double left = child.quality;
            const double right = 2.0 * log(static_cast<double>(node.visits)) / child.visits;
            const double score = left - C * sqrt(right);
            if (score < best_score)
            {
                best_score = score;
                best = i;
            }
        }
        return best;
    }

    static std::size_t Select(MctsWorkspace &workspace, const Params &params, double initial_cost, ClipScratch &clip)
    {
        std::size_t i = 0;
        while (!Terminal(workspace, workspace.nodes[i].state, params))
        {
            const auto &node = workspace.nodes[i];
            const auto part = node.state.parts[node.state.worst].part;
            if (node.child_count != workspace.parts[part].moves.size())
                return Expand(workspace, i, params, clip);
            i = BestChild(workspace, i, true, initial_cost);
            if (i == NoSearchNode)
                throw runtime_error("Wrong MCTS clip proposal!");
        }
        return i;
    }

    static bool RolloutSplit(MctsWorkspace &workspace, const Model &mesh, SearchPart &pos, SearchPart &neg,
                             const Params &params, Plane &cut, double &best_pos, double &best_neg, ClipScratch &clip)
    {
        double best_cost = INF;
        for (auto &plane : workspace.planes)
        {
            double cut_area;
            workspace.trial_pos.Clear();
            workspace.trial_neg.Clear();
            if (!Clip(mesh, workspace.trial_pos, workspace.trial_neg, plane, cut_area, clip) ||
                workspace.trial_pos.points.empty() || workspace.trial_neg.points.empty())
                continue;
            workspace.trial_pos.ComputeCH(workspace.hull_pos, workspace.hull);
            const double cost_pos = ComputeRv(workspace.trial_pos, workspace.hull_pos, params.rv_k);
            // The first side alone can rule out a strict improvement.
            if (cost_pos >= best_cost)
                continue;
            workspace.trial_neg.ComputeCH(workspace.hull_neg, workspace.hull);
            const double cost_neg = ComputeRv(workspace.trial_neg, workspace.hull_neg, params.rv_k);
            const double cost = max(cost_pos, cost_neg);
            if (cost < best_cost)
            {
                best_cost = cost;
                cut = plane;
                best_pos = cost_pos;
                best_neg = cost_neg;
                std::swap(pos.mesh, workspace.trial_pos);
                std::swap(neg.mesh, workspace.trial_neg);
            }
        }
        return best_cost < INF;
    }

    static double Rollout(MctsWorkspace &workspace, const SearchState &from, const Params &params, ClipScratch &clip)
    {
        const std::size_t mark = workspace.parts_used;
        auto &state = workspace.rollout;
        state.parts = from.parts;
        state.depth = from.depth;
        state.cost = from.cost;
        state.worst = from.worst;
        while (!Terminal(workspace, state, params))
        {
            const auto part = state.parts[state.worst].part;
            workspace.planes.clear();
            ComputeAxesAlignedClippingPlanes(workspace.parts[part].mesh, 1, workspace.planes, params.cut_axes);
            if (workspace.planes.empty())
                break;
            const auto first = ReserveParts(workspace, 2);
            auto &pos = workspace.parts[first];
            auto &neg = workspace.parts[first + 1];
            Plane plane{};
            double cost_pos, cost_neg;
            if (!RolloutSplit(workspace, workspace.parts[part].mesh, pos, neg, params, plane, cost_pos, cost_neg, clip))
                throw runtime_error("Wrong MCTS clip proposal!");
            workspace.path.push_back(plane);
            state.parts.erase(state.parts.begin() + state.worst);
            InitPart(pos, params);
            InitPart(neg, params);
            state.parts.push_back({first, 0, cost_pos});
            state.parts.push_back({first + 1, 0, cost_neg});
            state.cost += WorstCost(state);
            ++state.depth;
        }
        workspace.parts_used = mark;
        return state.cost / params.mcts_max_depth;
    }

    static void Backup(MctsWorkspace &workspace, std::size_t at, double reward)
    {
        auto &path = workspace.backtrack;
        path.assign(workspace.path.rbegin(), workspace.path.rend());
        while (at != NoSearchNode)
        {
            auto &node = workspace.nodes[at];
            if (node.state.depth == 0 && node.quality > reward)
                workspace.best_path = path;
            path.push_back(node.state.plane);
            ++node.visits;
            node.quality = min(node.quality, reward);
            at = node.parent;
        }
    }

    bool FindMctsCut(Model &mesh, Params &params, Plane &cut, ClipScratch &clip, MctsWorkspace &workspace)
    {
        // Reserve for ordinary profiles; indices remain valid if a larger budget grows the arrays.
        const std::size_t visits = static_cast<std::size_t>(std::clamp(params.mcts_iteration, 0, 255));
        const std::size_t depth = static_cast<std::size_t>(std::clamp(params.mcts_max_depth, 0, 8));
        workspace.nodes.reserve(visits + 1);
        workspace.parts.reserve(1 + 2 * (visits + depth));
        workspace.nodes_used = 0;
        workspace.parts_used = 0;
        workspace.best_path.clear();
        const auto root = AddNode(workspace, NoSearchNode);
        const auto initial = ReserveParts(workspace, 1);
        auto &part = workspace.parts[initial];
        part.mesh = mesh;
        InitPart(part, params);
        workspace.nodes[root].state.parts.push_back({initial, 0, INF});
        part.mesh.ComputeCH(workspace.hull_pos, workspace.hull);
        const double cost = ComputeRv(part.mesh, workspace.hull_pos, params.rv_k) / params.mcts_max_depth;
        for (int i = 0; i < params.mcts_iteration; ++i)
        {
            workspace.path.clear();
            const auto node = Select(workspace, params, cost, clip);
            const double reward = Rollout(workspace, workspace.nodes[node].state, params, clip);
            Backup(workspace, node, reward);
        }
        const auto best = BestChild(workspace, root, false, 0.1);
        if (best == NoSearchNode)
            return false;
        cut = workspace.nodes[best].state.plane;
        TernaryMCTS(mesh, params, cut, workspace.best_path, workspace.nodes[best].quality, clip, workspace.hull);
        return true;
    }
}
