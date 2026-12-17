#include <span>
#include <utility>
#include "mcts.h"
#include "process.h"

namespace coacd
{
    static Plane LoadSearchPlane(const SearchPlane &row)
    {
        Plane plane(row.a, row.b, row.c, row.d);
        plane.pFlag = row.pFlag;
        plane.p0 = row.p0;
        plane.p1 = row.p1;
        plane.p2 = row.p2;
        return plane;
    }

    static std::size_t ReserveParts(MctsWorkspace &workspace, std::size_t count)
    {
        const std::size_t start = workspace.parts_used;
        if (count > workspace.parts.max_size() - start)
            throw std::length_error("Too many MCTS parts");
        const std::size_t end = start + count;
        if (workspace.parts.size() < end)
            workspace.parts.resize(end);
        for (std::size_t i = start; i < end; ++i)
            workspace.parts[i].mesh.Clear();
        workspace.parts_used = end;
        return start;
    }

    static double PathCost(const Model &root, double rv_k, Plane &first_plane, vector<Plane> &path,
                           ClipScratch &scratch, MctsWorkspace &workspace)
    {
        // Tree evaluation is over. Reuse its mesh slots for this probe only.
        workspace.parts_used = 0;
        auto &parts = workspace.path_parts;
        parts.clear();
        size_t worst = 0, step = 0;
        double total = 0;
        do
        {
            const auto first = ReserveParts(workspace, 2);
            const Model &parent = step == 0 ? root : workspace.parts[parts[worst].part].mesh;
            Plane &plane = step == 0 ? first_plane : path[path.size() - 1 - step];
            auto &pos = workspace.parts[first].mesh;
            auto &neg = workspace.parts[first + 1].mesh;
            if (!Clip(parent, pos, neg, plane, scratch)) return INF;
            pos.ComputeCH(workspace.hull_pos, workspace.hull);
            neg.ComputeCH(workspace.hull_neg, workspace.hull);
            const double pos_score = ComputeRv(pos, workspace.hull_pos, rv_k);
            const double neg_score = ComputeRv(neg, workspace.hull_neg, rv_k);

            if (step == 0)
            {
                total = max(pos_score, neg_score);
                if (path.size() <= 1) break;
                worst = pos_score > neg_score ? 0 : 1;
            }
            else
            {
                mcts_rows::EraseChoice(parts, worst);
                parts.pop_back();
            }

            parts.push_back({first, pos_score});
            parts.push_back({first + 1, neg_score});
            if (step != 0)
            {
                worst = mcts_rows::RefinementWorst(parts, total);
                total += parts[worst].cost;
            }
        } while (++step < path.size());
        return total / path.size();
    }

    static void TernaryMCTS(const Model &mesh, const Params &params, Plane &best, vector<Plane> &path,
                            double best_cost, ClipScratch &scratch, MctsWorkspace &workspace)
    {
        const auto cost = [&](Plane &plane) { return PathCost(mesh, params.rv_k, plane, path, scratch, workspace); };
        const double *bbox = mesh.bbox;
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

    static void AppendAxisPlanes(const Model &mesh, int mcts_nodes, vector<Plane> &planes, unsigned cut_axes)
    {
        const double *bbox = mesh.bbox;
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
    }

    static void InitMoves(MctsWorkspace &workspace, SearchPart &part, const Model &mesh, const Params &params)
    {
        auto &moves = workspace.moves;
        const auto start = moves.size();
        AppendAxisPlanes(mesh, params.mcts_nodes, moves, params.cut_axes);
        if (start != moves.size()) std::shuffle(moves.begin() + start, moves.end(), coacd::random_engine);
        part.first_move = start;
        part.move_count = moves.size() - start;
    }

    static const Model &SearchMesh(const MctsWorkspace &workspace, const Model &root, std::size_t part)
    {
        return part == 0 ? root : workspace.parts[part].mesh;
    }

    static void ReserveChoices(MctsWorkspace &workspace, SearchState &state, std::size_t count)
    {
        const auto start = workspace.choices.size();
        if (count > workspace.choices.max_size() - start)
            throw std::length_error("Too many MCTS choices");
        workspace.choices.resize(start + count);
        state.first_choice = start;
        state.choice_count = count;
    }

    static std::size_t AddNode(MctsWorkspace &workspace, std::size_t parent)
    {
        const std::size_t i = workspace.nodes.size();
        workspace.nodes.emplace_back();
        mcts_rows::LinkNode(workspace.nodes, i, parent);
        return i;
    }

    static bool Terminal(const MctsWorkspace &workspace, int depth, std::size_t part, const Params &params)
    {
        return depth >= params.mcts_max_depth || workspace.parts[part].move_count == 0;
    }

    static void ScorePair(Model &pos, Model &neg, const Params &params, MctsWorkspace &workspace,
                          double &cost_pos, double &cost_neg)
    {
        pos.ComputeCH(workspace.hull_pos, workspace.hull);
        neg.ComputeCH(workspace.hull_neg, workspace.hull);
        cost_pos = ComputeRv(pos, workspace.hull_pos, params.rv_k);
        cost_neg = ComputeRv(neg, workspace.hull_neg, params.rv_k);
    }

    static std::size_t Expand(MctsWorkspace &workspace, const Model &root, std::size_t parent,
                              const Params &params, ClipScratch &clip)
    {
        const auto child = AddNode(workspace, parent);
        const auto &source = workspace.nodes[parent].state;
        auto &target = workspace.nodes[child].state;
        const auto selected_part = mcts_rows::WorstPart({workspace.nodes, workspace.choices}, parent);
        // Only the worst choice advances. Successful children replace it;
        // declined children are terminal. AddNode counted this attempt.
        const auto move = workspace.nodes[parent].child_count - 1;
        assert(move < workspace.parts[selected_part].move_count);
        Plane plane = workspace.moves[workspace.parts[selected_part].first_move + move];
        const auto first = ReserveParts(workspace, 2);
        auto &pos = workspace.parts[first];
        auto &neg = workspace.parts[first + 1];
        if (!Clip(SearchMesh(workspace, root, selected_part), pos.mesh, neg.mesh, plane, clip))
        {
            workspace.parts_used = first;
            ReserveChoices(workspace, target, source.choice_count);
            const auto previous = mcts_rows::Choices(workspace.choices, source);
            std::copy(previous.begin(), previous.end(), workspace.choices.data() + target.first_choice);
            target.depth = params.mcts_max_depth;
            target.cost = INF;
            return child;
        }

        double cost_pos, cost_neg;
        ScorePair(pos.mesh, neg.mesh, params, workspace, cost_pos, cost_neg);
        InitMoves(workspace, pos, pos.mesh, params);
        InitMoves(workspace, neg, neg.mesh, params);
        ReserveChoices(workspace, target, source.choice_count + 1);
        const auto next = std::span(workspace.choices).subspan(target.first_choice, target.choice_count);
        if (!mcts_rows::SplitChoices(mcts_rows::Choices(workspace.choices, source), source.worst,
                                     {first, cost_pos}, {first + 1, cost_neg}, next))
            throw std::length_error("Too many MCTS choices");
        target.plane = {plane.a, plane.b, plane.c, plane.d, plane.pFlag, plane.p0, plane.p1, plane.p2};
        target.cost = source.cost + mcts_rows::WorstCost(next, target.worst);
        target.depth = source.depth + 1;
        return child;
    }

    static std::size_t Select(MctsWorkspace &workspace, const Model &root, const Params &params,
                              double initial_cost, ClipScratch &clip)
    {
        std::size_t i = 0;
        for (;;)
        {
            const auto &node = workspace.nodes[i];
            const auto part = mcts_rows::WorstPart({workspace.nodes, workspace.choices}, i);
            if (Terminal(workspace, node.state.depth, part, params)) return i;
            if (node.child_count != workspace.parts[part].move_count)
                return Expand(workspace, root, i, params, clip);
            i = mcts_rows::BestChild(workspace.nodes, i, true, initial_cost);
            if (i == NoSearchNode)
                throw runtime_error("Wrong MCTS clip proposal!");
        }
    }

    static bool RolloutSplit(MctsWorkspace &workspace, const Model &mesh, SearchPart &pos, SearchPart &neg,
                             const Params &params, Plane &cut, double &best_pos, double &best_neg, ClipScratch &clip)
    {
        double best_cost = INF;
        for (auto &plane : workspace.planes)
        {
            workspace.trial_pos.Clear();
            workspace.trial_neg.Clear();
            if (!Clip(mesh, workspace.trial_pos, workspace.trial_neg, plane, clip) ||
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

    static double Rollout(MctsWorkspace &workspace, const Model &root, const SearchState &from,
                          const Params &params, ClipScratch &clip)
    {
        const std::size_t mark = workspace.parts_used;
        const std::size_t move_mark = workspace.moves.size();
        auto &choices = workspace.path_parts;
        {
            const auto source = mcts_rows::Choices(workspace.choices, from);
            choices.assign(source.begin(), source.end());
        }
        mcts_rows::RolloutState state{from.worst, from.depth, from.cost};
        for (;;)
        {
            const auto part = choices[state.worst].part;
            if (Terminal(workspace, state.depth, part, params)) break;
            workspace.planes.clear();
            AppendAxisPlanes(SearchMesh(workspace, root, part), 1, workspace.planes, params.cut_axes);
            if (workspace.planes.empty())
                break;
            const auto first = ReserveParts(workspace, 2);
            auto &pos = workspace.parts[first];
            auto &neg = workspace.parts[first + 1];
            Plane plane{};
            double cost_pos, cost_neg;
            if (!RolloutSplit(workspace, SearchMesh(workspace, root, part), pos, neg, params, plane, cost_pos, cost_neg, clip))
                throw runtime_error("Wrong MCTS clip proposal!");
            workspace.path.push_back(plane);
            mcts_rows::EraseChoice(choices, state.worst);
            choices.pop_back();
            InitMoves(workspace, pos, pos.mesh, params);
            InitMoves(workspace, neg, neg.mesh, params);
            choices.push_back({first, cost_pos});
            choices.push_back({first + 1, cost_neg});
            mcts_rows::AdvanceRollout(choices, state);
        }
        workspace.parts_used = mark;
        workspace.moves.resize(move_mark);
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
            path.push_back(LoadSearchPlane(node.state.plane));
            ++node.visits;
            node.quality = min(node.quality, reward);
            at = node.parent;
        }
    }

    bool FindMctsCut(const Model &mesh, const Params &params, Plane &cut, ClipScratch &clip, MctsWorkspace &workspace)
    {
        // Reserve for ordinary profiles; indices remain valid if a larger budget grows the arrays.
        const std::size_t visits = static_cast<std::size_t>(std::clamp(params.mcts_iteration, 0, 255));
        const std::size_t depth = static_cast<std::size_t>(std::clamp(params.mcts_max_depth, 0, 8));
        workspace.nodes.reserve(visits + 1);
        workspace.parts.reserve(1 + 2 * (visits + depth));
        workspace.nodes.clear();
        workspace.moves.clear();
        workspace.choices.clear();
        workspace.choices.reserve((visits + 1) * (depth + 1));
        workspace.parts_used = 0;
        workspace.best_path.clear();
        const auto root = AddNode(workspace, NoSearchNode);
        const auto initial = ReserveParts(workspace, 1);
        InitMoves(workspace, workspace.parts[initial], mesh, params);
        ReserveChoices(workspace, workspace.nodes[root].state, 1);
        workspace.choices[0] = {initial, INF};
        mesh.ComputeCH(workspace.hull_pos, workspace.hull);
        const double cost = ComputeRv(mesh, workspace.hull_pos, params.rv_k) / params.mcts_max_depth;
        for (int i = 0; i < params.mcts_iteration; ++i)
        {
            workspace.path.clear();
            const auto node = Select(workspace, mesh, params, cost, clip);
            const double reward = Rollout(workspace, mesh, workspace.nodes[node].state, params, clip);
            Backup(workspace, node, reward);
        }
        const auto best = mcts_rows::BestChild(workspace.nodes, root, false, 0.1);
        if (best == NoSearchNode)
            return false;
        cut = LoadSearchPlane(workspace.nodes[best].state.plane);
        TernaryMCTS(mesh, params, cut, workspace.best_path, workspace.nodes[best].quality, clip, workspace);
        return true;
    }
}
