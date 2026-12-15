#include <stdint.h>
#include <utility>
#include "mcts.h"
#include "process.h"

namespace coacd
{
    static bool clip_by_path(Model &m, double &final_cost, Params &params, Plane &first_plane,
                             vector<Plane> &best_path, ClipScratch &scratch, QuickHullWorkspace &hull)
    {
        int worst_idx = 0;
        vector<double> scores;
        vector<Model> parts;
        bool flag;
        double tmp;
        double max_cost;

        Model pos, neg, posCH, negCH;
        flag = Clip(m, pos, neg, first_plane, tmp, scratch);
        if (!flag)
        {
            final_cost = INF;
            return false;
        }
        pos.ComputeCH(posCH, hull);
        neg.ComputeCH(negCH, hull);
        double pos_cost = ComputeRv(pos, posCH, params.rv_k);
        double neg_cost = ComputeRv(neg, negCH, params.rv_k);
        scores.push_back(pos_cost);
        scores.push_back(neg_cost);
        parts.push_back(pos);
        parts.push_back(neg);

        if (pos_cost > neg_cost)
            worst_idx = 0;
        else
            worst_idx = 1;

        final_cost = max(pos_cost, neg_cost);
        int N = (int)best_path.size();
        for (int i = 1; i < N; i++)
        {
            Model _pos, _neg, _posCH, _negCH;
            flag = Clip(parts[worst_idx], _pos, _neg, best_path[N - 1 - i], tmp, scratch);
            if (!flag)
            {
                final_cost = INF;
                return false;
            }
            _pos.ComputeCH(_posCH, hull);
            _neg.ComputeCH(_negCH, hull);
            double _pos_cost = ComputeRv(_pos, _posCH, params.rv_k);
            double _neg_cost = ComputeRv(_neg, _negCH, params.rv_k);

            vector<double> _scores;
            vector<Model> _parts;
            for (int j = 0; j < (int)parts.size(); j++)
            {
                if (j != worst_idx)
                {
                    _scores.push_back(scores[j]);
                    _parts.push_back(parts[j]);
                }
            }
            scores = _scores;
            parts = _parts;
            _scores.clear();
            _parts.clear();

            scores.push_back(_pos_cost);
            scores.push_back(_neg_cost);
            parts.push_back(_pos);
            parts.push_back(_neg);

            max_cost = scores[0];
            worst_idx = 0;
            for (int j = 1; j < (int)scores.size(); j++)
                if (scores[j] > final_cost)
                {
                    worst_idx = j;
                    max_cost = scores[j];
                }

            final_cost += max_cost;
        }
        final_cost /= N;

        return true;
    }

    static bool TernaryMCTS(Model &m, Params &params, Plane &bestplane, vector<Plane> &best_path, double best_cost,
                     ClipScratch &scratch, QuickHullWorkspace &hull, bool mode = true, double epsilon = 0.0001)
    {
        double *bbox = m.GetBBox();
        double interval;
        double minItv = 0.01;
        size_t thres = 10;
        double best_within_three = INF;
        Plane best_plane_within_three;
        double Hmin;
        bool flag;

        if (fabs(bestplane.a - 1.0) < 1e-4 || !mode)
        {
            double left, right;
            interval = max(0.01, abs(bbox[0] - bbox[1]) / ((double)params.mcts_nodes + 1));
            if (mode == true)
            {
                left = max(bbox[0] + minItv, -1.0 * bestplane.d - interval);
                right = min(bbox[1] - minItv, -1.0 * bestplane.d + interval);
            }
            else
            {
                left = bbox[0] + minItv;
                right = bbox[1] - minItv;
            }
            if (mode && left > right)
                return false;
            size_t iter = 0;
            double res = 0;
            while (left + epsilon < right && iter++ < thres)
            {
                Model pos1, neg1, posCH1, negCH1, pos2, neg2, posCH2, negCH2;
                double margin = (right - left) / 3.0;
                double m1 = left + margin;
                double m2 = m1 + margin;
                Plane p1 = Plane(1.0, 0.0, 0.0, -m1), p2 = Plane(1.0, 0.0, 0.0, -m2);

                double E1;
                flag = clip_by_path(m, E1, params, p1, best_path, scratch, hull);

                double E2;
                flag = clip_by_path(m, E2, params, p2, best_path, scratch, hull);

                if (E1 < E2)
                {
                    right = m2;
                    res = m1;
                }
                else
                {
                    left = m1;
                    res = m2;
                }
            }
            Plane tp;
            tp = Plane(1.0, 0.0, 0.0, -res);
            flag = clip_by_path(m, Hmin, params, tp, best_path, scratch, hull);

            if (Hmin < best_cost)
                bestplane = tp;
            if (!mode)
            {
                if (Hmin < best_within_three)
                {
                    best_within_three = Hmin;
                    best_plane_within_three = bestplane;
                }
            }
        }
        if (fabs(bestplane.b - 1.0) < 1e-4 || !mode)
        {
            double left, right;
            interval = max(0.01, abs(bbox[2] - bbox[3]) / ((double)params.mcts_nodes + 1));
            if (mode == true)
            {
                left = max(bbox[2] + minItv, -1.0 * bestplane.d - interval);
                right = min(bbox[3] - minItv, -1.0 * bestplane.d + interval);
            }
            else
            {
                left = bbox[2] + minItv;
                right = bbox[3] - minItv;
            }
            if (mode && left > right)
                return false;
            size_t iter = 0;
            double res = 0;
            while (left + epsilon < right && iter++ < thres)
            {
                Model pos1, neg1, posCH1, negCH1, pos2, neg2, posCH2, negCH2;
                double margin = (right - left) / 3.0;
                double m1 = left + margin;
                double m2 = m1 + margin;
                Plane p1 = Plane(0.0, 1.0, 0.0, -m1), p2 = Plane(0.0, 1.0, 0.0, -m2);

                double E1;
                flag = clip_by_path(m, E1, params, p1, best_path, scratch, hull);

                double E2;
                flag = clip_by_path(m, E2, params, p2, best_path, scratch, hull);
                if (E1 < E2)
                {
                    right = m2;
                    res = m1;
                }
                else
                {
                    left = m1;
                    res = m2;
                }
            }
            Plane tp;
            tp = Plane(0.0, 1.0, 0.0, -res);
            flag = clip_by_path(m, Hmin, params, tp, best_path, scratch, hull);

            if (Hmin < best_cost)
                bestplane = tp;
            if (!mode)
            {
                if (Hmin < best_within_three)
                {
                    best_within_three = Hmin;
                    best_plane_within_three = bestplane;
                }
            }
        }
        if (fabs(bestplane.c - 1.0) < 1e-4 || !mode)
        {
            double left, right;
            interval = max(0.01, abs(bbox[4] - bbox[5]) / ((double)params.mcts_nodes + 1));
            if (mode == true)
            {
                left = max(bbox[4] + minItv, -1.0 * bestplane.d - interval);
                right = min(bbox[5] - minItv, -1.0 * bestplane.d + interval);
            }
            else
            {
                left = bbox[4] + minItv;
                right = bbox[5] - minItv;
            }
            if (mode && left > right)
                return false;
            size_t iter = 0;
            double res = 0;
            while (left + epsilon < right && iter++ < thres)
            {
                Model pos1, neg1, posCH1, negCH1, pos2, neg2, posCH2, negCH2;
                double margin = (right - left) / 3.0;
                double m1 = left + margin;
                double m2 = m1 + margin;
                Plane p1 = Plane(0.0, 0.0, 1.0, -m1), p2 = Plane(0.0, 0.0, 1.0, -m2);

                double E1;
                flag = clip_by_path(m, E1, params, p1, best_path, scratch, hull);

                double E2;
                flag = clip_by_path(m, E2, params, p2, best_path, scratch, hull);
                if (E1 < E2)
                {
                    right = m2;
                    res = m1;
                }
                else
                {
                    left = m1;
                    res = m2;
                }
            }
            Plane tp;
            tp = Plane(0.0, 0.0, 1.0, -res);
            flag = clip_by_path(m, Hmin, params, tp, best_path, scratch, hull);

            if (Hmin < best_cost)
                bestplane = tp;
            if (!mode)
            {
                if (Hmin < best_within_three)
                {
                    best_within_three = Hmin;
                    best_plane_within_three = bestplane;
                }
            }
        }
        if (!mode)
        {
            if (best_within_three > INF - 1)
                return false;
            bestplane = best_plane_within_three;
        }

        return true;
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
