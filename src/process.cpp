#include "./process.h"
#include "mcts.h"
#include "config.h"
#include "bvh.h"
#include "../public/coacd.h"
#ifdef COACD_EXPERIMENTAL_HULLS
#include "hull_experiment.h"
#endif

#include <algorithm>
#include <chrono>
#include <cmath>
#include <compare>
#include <iostream>
#include <stdexcept>
#include <vector>

#if defined(WITH_STD_THREADS)
#include <thread>
#include <mutex>
#endif

namespace coacd
{
    thread_local std::mt19937 random_engine;

    bool IsManifold(Model &input)
    {
        logger::info(" - Manifold Check");
        clock_t start, end;
        start = clock();
        // Sort scratch edges, not input geometry. Check duplicates before missing reverses.
        {
            struct Edge
            {
                int low, high;
                bool reversed;
                auto operator<=>(const Edge &) const = default;
            };
            vector<Edge> edges;
            if (input.triangles.size() > edges.max_size() / 3)
                throw std::length_error("Too many edges for manifold check");
            edges.reserve(3 * input.triangles.size());
            for (const vec3i &tri : input.triangles)
            {
                for (int j = 0; j < 3; ++j)
                {
                    const int from = tri[j], to = tri[(j + 1) % 3];
                    edges.push_back({min(from, to), max(from, to), from > to});
                }
            }
            std::sort(edges.begin(), edges.end());
            if (std::adjacent_find(edges.begin(), edges.end()) != edges.end())
            {
                logger::info("\tWrong triangle orientation");
                end = clock();
                logger::info("Manifold Check Time: {}s", double(end - start) / CLOCKS_PER_SEC);
                return false;
            }
            for (size_t i = 0; i < edges.size();)
            {
                const Edge &edge = edges[i++];
                if (edge.low == edge.high) // A self-edge is its own reverse.
                    continue;
                if (i == edges.size() || edges[i].low != edge.low || edges[i].high != edge.high)
                {
                    logger::info("\tUnclosed mesh");
                    end = clock();
                    logger::info("Manifold Check Time: {}s", double(end - start) / CLOCKS_PER_SEC);
                    return false;
                }
                ++i;
            }
        }
        logger::info("[1/3] Edge check finish");

        // Check self-intersection
        BVH bvhTree(input);
        for (int i = 0; i < (int)input.triangles.size(); i++)
        {
            bool is_intersect = bvhTree.IntersectBVH(input.triangles[i]);
            if (is_intersect)
            {
                logger::info("\tTriangle self-intersection");
                end = clock();
                logger::info("Manifold Check Time: {}s", double(end - start) / CLOCKS_PER_SEC);
                return false;
            }
        }
        logger::info("[2/3] Self-intersection check finish");

        // Check triange orientation
        double mesh_vol = MeshVolume(input);
        if (mesh_vol < 0)
        {
            // Reverse all the triangles
            for (int i = 0; i < (int)input.triangles.size(); i++)
                std::swap(input.triangles[i][0], input.triangles[i][1]);
        }
        end = clock();

        logger::info("[3/3] Triangle orientation check finish. Reversed: {}", mesh_vol < 0);
        logger::info("Manifold Check Time: {}s", double(end - start) / CLOCKS_PER_SEC);

        return true;
    }

    static double EdgeLength(const vec3d &a, const vec3d &b)
    {
        return sqrt(pow(a[0] - b[0], 2) + pow(a[1] - b[1], 2) + pow(a[2] - b[2], 2));
    }

    void DecimateCH(Model &ch, int tgt_pts, const std::string &apx_mode, HullScratch &hull)
    {
        if (tgt_pts >= (int)ch.points.size())
            return;

        vector<int> rm_pt_idxs;
        int n_pts = (int)ch.points.size();
        int tgt_n = min(tgt_pts, (int)ch.points.size());

        // compute edges
        vector<pair<double, pair<int, int>>> edge_costs;
        for (int i = 0; i < (int)ch.triangles.size(); i++)
        {
            for (int j = 0; j < 3; j++)
                if (ch.triangles[i][j] > ch.triangles[i][(j + 1) % 3])
                {
                    double cost = EdgeLength(ch.points[ch.triangles[i][j]], ch.points[ch.triangles[i][(j + 1) % 3]]);

                    edge_costs.push_back({cost, {ch.triangles[i][j], ch.triangles[i][(j + 1) % 3]}});
                }
        }

        while (n_pts > tgt_n)
        {
            // sort the points by the cost
            sort(edge_costs.begin(), edge_costs.end());

            // remove the edge with the smallest cost
            pair<int, int> edge = edge_costs[0].second;
            vec3d new_pt = {0.5 * (ch.points[edge.first][0] + ch.points[edge.second][0]),
                            0.5 * (ch.points[edge.first][1] + ch.points[edge.second][1]),
                            0.5 * (ch.points[edge.first][2] + ch.points[edge.second][2])};

            rm_pt_idxs.push_back(edge.first);
            rm_pt_idxs.push_back(edge.second);

            ch.points.push_back(new_pt);
            n_pts -= 1;
            edge_costs[0].first = INF;

            // update the neighboring edge costs
            int new_pt_idx = ch.points.size() - 1;
            for (int i = 0; i < (int)edge_costs.size(); i++)
            {
                if (edge_costs[i].second.first == edge.first && edge_costs[i].second.second == edge.second)
                    edge_costs[i].first = INF;
                else if (edge_costs[i].second.first == edge.first || edge_costs[i].second.first == edge.second)
                {
                    edge_costs[i].first = EdgeLength(ch.points[new_pt_idx], ch.points[edge_costs[i].second.second]);
                    edge_costs[i].second.first = new_pt_idx;
                }
                else if (edge_costs[i].second.second == edge.first || edge_costs[i].second.second == edge.second)
                {
                    edge_costs[i].first = EdgeLength(ch.points[edge_costs[i].second.first], ch.points[new_pt_idx]);
                    edge_costs[i].second.second = edge_costs[i].second.first;
                    edge_costs[i].second.first = new_pt_idx; // larger idx should be the first!
                }
            }
        }

        // remove the points and add new points
        Model new_ch;
        for (int i = 0; i < (int)ch.points.size(); i++)
        {
            if (find(rm_pt_idxs.begin(), rm_pt_idxs.end(), i) == rm_pt_idxs.end())
                new_ch.points.push_back(ch.points[i]);
        }

        new_ch.ComputeAPX(ch, apx_mode, hull);
    }

    void DecimateConvexHulls(vector<Model> &cvxs, Params &params, HullScratch &hull)
    {
        logger::info(" - Simplify Convex Hulls");
        for (int i = 0; i < (int)cvxs.size(); i++)
        {
            DecimateCH(cvxs[i], params.max_ch_vertex, params.apx_mode, hull);
        }
    }

    void MergeCH(Model &ch1, Model &ch2, Model &ch, Params &params, HullScratch &hull)
    {
        // Both box and convex hull construction consume only the ordered points.
        Model merge;
        merge.points.reserve(ch1.points.size() + ch2.points.size());
        merge.points.insert(merge.points.end(), ch1.points.begin(), ch1.points.end());
        merge.points.insert(merge.points.end(), ch2.points.begin(), ch2.points.end());
        merge.ComputeAPX(ch, params.apx_mode, hull);
    }

    void MergeConvexHulls(vector<Model> &partMeshs, vector<Model> &cvxs, Params &params,
                         ScoreScratch &score_scratch, HullScratch &hull, double threshold, OutputRange *output)
    {
        logger::info(" - Merge Convex Hulls");
        size_t nConvexHulls = (size_t)cvxs.size();

        if (nConvexHulls > 1)
        {
            int bound = ((((nConvexHulls - 1) * nConvexHulls)) >> 1);
            // The cost of a merge is measured between the merged hull and the
            // union of the two parts' original meshes, so it always states how
            // concave the resulting hull is with respect to the geometry it has
            // to cover. Measuring against the two hulls instead would only give
            // the increment added by this one merge, and those increments
            // accumulate silently over successive merges.
            // partMeshs mirrors cvxs: every index change applied to cvxs below
            // must be applied to it as well.
            // Populate the cost matrix
            vector<double> costMatrix;
            costMatrix.resize(bound); // only keeps the top half of the matrix

            struct PairGeometry
            {
                Model hull, mesh;
            };
            PairGeometry serial_pair;
            auto score_pair = [&](size_t a, size_t b, ScoreScratch &scratch, HullScratch &hull_scratch, PairGeometry &pair) {
                MergeCH(cvxs[a], cvxs[b], pair.hull, params, hull_scratch);
                MergeMesh(partMeshs[a], partMeshs[b], pair.mesh);
                return ComputeHCost(pair.mesh, pair.hull, scratch, params.rv_k, params.resolution);
            };

            auto process_index = [&](int idx, ScoreScratch &scratch, HullScratch &hull_scratch, PairGeometry &pair) {
                // Sampling inside ComputeHCost draws from the thread-local
                // engine; reseed per pair so the cost does not depend on what
                // this worker thread happened to process before.
                random_engine.seed(params.seed);
                size_t local_p1 = (size_t)(sqrt(8 * idx + 1) - 1) >> 1; // compute nearest triangle number index
                size_t sum = (local_p1 * (local_p1 + 1)) >> 1;          // compute nearest triangle number from index
                size_t local_p2 = idx - sum;                        // modular arithmetic from triangle number
                local_p1++;

                double dist = MeshDist(cvxs[local_p1], cvxs[local_p2]);
                costMatrix[idx] = dist < threshold ? score_pair(local_p1, local_p2, scratch, hull_scratch, pair) : INF;
            };

#if defined(_OPENMP)
            #pragma omp parallel default(none) shared(bound, process_index)
            {
                ScoreScratch scratch{};
                HullScratch hull_scratch;
                PairGeometry pair;
                #pragma omp for
                for (int idx = 0; idx < bound; ++idx)
                    process_index(idx, scratch, hull_scratch, pair);
            }
#elif defined(WITH_STD_THREADS)
            // Fallback to standard library multi-threading when explicitly requested.
            unsigned int num_threads = std::thread::hardware_concurrency();
            if (num_threads == 0) num_threads = 4; // Thread count bounds fallback
            num_threads = std::min(static_cast<unsigned int>(bound), num_threads);
            
            std::vector<std::thread> threads;
            threads.reserve(num_threads);
            std::vector<std::exception_ptr> exceptions(num_threads);
            int chunk_size = (bound + num_threads - 1) / num_threads;
            
            for (unsigned int t = 0; t < num_threads; ++t)
            {
            	threads.emplace_back([t, chunk_size, bound, &process_index, &exceptions]() {
                    try {
                        ScoreScratch scratch{};
                        HullScratch hull_scratch;
                        PairGeometry pair;
                        int start_idx = t * chunk_size;
                        int end_idx = std::min(start_idx + chunk_size, bound);
                        for (int idx = start_idx; idx < end_idx; ++idx)
                        {
                            process_index(idx, scratch, hull_scratch, pair);
                        }
                    } catch (...) {
                        exceptions[t] = std::current_exception();
                    }
            	});
            }
            
            for (auto& th : threads)
            {
            	if (th.joinable())
            	{
            		th.join();
            	}
            }

            for (auto& exc : exceptions)
            {
                if (exc)
                {
                    std::rethrow_exception(exc);
                }
            }
#else
            // Fallback to sequential execution when OpenMP and standard threads are disabled.
            for (int idx = 0; idx < bound; ++idx)
            {
                process_index(idx, score_scratch, hull, serial_pair);
            }
#endif

            size_t costSize = (size_t)cvxs.size();

            while (true)
            {
                // Search for lowest cost
                double bestCost = INF;
                const int32_t addr = FindMinimumElement(costMatrix, &bestCost, 0, (int32_t)costMatrix.size());
                if (addr < 0)
                {
                    logger::warn("No more convex hulls to merge, cannot reach the given convex hull limits");
                    break;
                }

                if (output && params.max_convex_hull > 0)
                {
                    // The pair costs and their order do not use the tuning threshold or hull cap.
                    // Constrain only the setting(s) needed to keep this merge or stop decision.
                    if (!(bestCost > params.threshold))
                    {
                        if (bestCost > output->threshold_begin) output->threshold_begin = bestCost;
                    }
                    else if ((int)cvxs.size() <= params.max_convex_hull)
                    {
                        output->threshold_end = std::min(output->threshold_end, bestCost);
                        output->hull_min = std::max(output->hull_min, (int)cvxs.size());
                    }
                    else
                        output->hull_max = std::min(output->hull_max, (int)cvxs.size() - 1);
                }
                if (params.max_convex_hull <= 0)
                {
                    // if dose not set max nConvexHull, stop the merging when bestCost is larger than the threshold
                    if (bestCost > params.threshold)
                        break;
                }
                else
                {
                    // if set the max nConvexHull, ignore the threshold limitation and stio the merging untill # part reach the constraint
                    if ((int)cvxs.size() <= params.max_convex_hull && bestCost > params.threshold)
                    {
                        if (bestCost > params.threshold + 0.005 && (int)cvxs.size() == params.max_convex_hull)
                            logger::warn("Max concavity {} exceeds the threshold {} due to {} convex hull limitation", bestCost, params.threshold, params.max_convex_hull);
                        break;
                    }
                }

                const size_t addrI = (static_cast<int32_t>(sqrt(1 + (8 * addr))) - 1) >> 1;
                const size_t p1 = addrI + 1;
                const size_t p2 = addr - ((addrI * (addrI + 1)) >> 1);
                // printf("addr %ld, addrI %ld, p1 %ld, p2 %ld\n", addr, addrI, p1, p2);
                assert(p1 >= 0);
                assert(p2 >= 0);
                assert(p1 < costSize);
                assert(p2 < costSize);

                // Make the lowest cost row and column into a new hull
                Model cch, cmesh;
                MergeCH(cvxs[p1], cvxs[p2], cch, params, hull);
                MergeMesh(partMeshs[p1], partMeshs[p2], cmesh);
                cvxs[p2] = std::move(cch);
                partMeshs[p2] = std::move(cmesh);

                std::swap(cvxs[p1], cvxs[cvxs.size() - 1]);
                cvxs.pop_back();
                std::swap(partMeshs[p1], partMeshs[partMeshs.size() - 1]);
                partMeshs.pop_back();

                costSize = costSize - 1;

                // Calculate costs versus the new hull, keeping pair and matrix order.
                auto new_cost = [&](size_t i) {
                    if (!(MeshDist(cvxs[p2], cvxs[i]) < threshold)) return INF;
                    random_engine.seed(params.seed);
                    return score_pair(p2, i, score_scratch, hull, serial_pair);
                };
                size_t rowIdx = ((p2 - 1) * p2) >> 1;
                for (size_t i = 0; i < p2; ++i)
                    costMatrix[rowIdx++] = new_cost(i);

                rowIdx += p2;
                for (size_t i = p2 + 1; i < costSize; ++i)
                {
                    costMatrix[rowIdx] = new_cost(i);
                    rowIdx += i;
                }

                // Move the top column in to replace its space
                const size_t erase_idx = ((costSize - 1) * costSize) >> 1;
                if (p1 < costSize)
                {
                    rowIdx = (addrI * p1) >> 1;
                    size_t top_row = erase_idx;
                    for (size_t i = 0; i < p1; ++i)
                    {
                        if (i != p2)
                            costMatrix[rowIdx] = costMatrix[top_row];
                        ++rowIdx;
                        ++top_row;
                    }

                    ++top_row;
                    rowIdx += p1;
                    for (size_t i = p1 + 1; i < costSize; ++i)
                    {
                        costMatrix[rowIdx] = costMatrix[top_row++];
                        rowIdx += i;
                    }
                }
                costMatrix.resize(erase_idx);
            }
        }
    }

    void ExtrudeCH(Model &ch, Plane overlap_plane, Params &params, HullScratch &hull, double margin)
    {
        vec3d normal = {overlap_plane.a, overlap_plane.b, overlap_plane.c};

        // decide the extrude direction by other points of the ch
        int side = 0;
        for (int i = 0; i < (int)ch.points.size(); i++)
        {
            vec3d p = ch.points[i];
            side += overlap_plane.Side(p, 1e-4);
        }
        side = side > 0 ? 1 : -1;

        for (int i = 0; i < (int)ch.points.size(); i++)
        {
            if (overlap_plane.Side(ch.points[i], 1e-4) == 0)
                ch.points[i] = {ch.points[i][0] - side * margin * normal[0],
                                ch.points[i][1] - side * margin * normal[1],
                                ch.points[i][2] - side * margin * normal[2]};
        }

        Model tmp;
        ch.ComputeAPX(tmp, params.apx_mode, hull);
        ch = tmp;
    }

    void ExtrudeConvexHulls(vector<Model> &cvxs, Params &params, HullScratch &hull, double eps)
    {
        logger::info(" - Extrude Convex Hulls");
        for (int i = 0; i < (int)cvxs.size(); i++)
        {
            for (int j = 0; j < (int)cvxs.size(); j++)
            {
                Model convex1 = cvxs[i], convex2 = cvxs[j];
                Plane overlap_plane;

                double dist = MeshDist(convex1, convex2);
                bool flag = ComputeOverlapFace(convex1, convex2, overlap_plane);

                // only extrude the convex hulls along the normal of overlap plane
                if (dist < eps && flag)
                {
                    ExtrudeCH(convex1, overlap_plane, params, hull, params.extrude_margin);
                    cvxs[i] = convex1;
                    ExtrudeCH(convex2, overlap_plane, params, hull, params.extrude_margin);
                    cvxs[j] = convex2;
                }
            }
        }
    }

    void Compute(Model &&mesh, Params &params, CutCache *cuts, vector<Model> &parts)
    {
        parts.clear();
        vector<Model> InputParts, next_parts, pmeshs;
        InputParts.push_back(std::move(mesh));
        vector<int> input_ids, next_ids;
        if (cuts)
        {
            if (cuts->nodes.empty()) cuts->nodes.emplace_back();
            input_ids.push_back(0);
            cuts->searched = cuts->reused = 0;
            cuts->output = {};
        }
        const auto partition_start = std::chrono::steady_clock::now();

#if defined(_OPENMP)
        double start, end;
        start = omp_get_wtime();
#elif defined(WITH_STD_THREADS)
        auto start_time = std::chrono::steady_clock::now();
#else
        clock_t start, end;
        start = clock();
#endif

        logger::info("# Points: {}", InputParts.front().points.size());
        logger::info("# Triangles: {}", InputParts.front().triangles.size());
        logger::info(" - Decomposition (MCTS)");

        struct PartitionWorkspace
        {
            ClipScratch clip;
            MctsWorkspace mcts;
            ScoreScratch scoring;
        };
        PartitionWorkspace partition_workspace{};
        struct PartitionResult
        {
            Model pos, neg; // Completed parts store their hull in pos.
            double score = 0;
            bool done = false, searched = false, reused = false;
        };
        vector<PartitionResult> results;
        size_t iter = 0;
        while (!InputParts.empty())
        {
            logger::info("iter {} ---- waiting pool: {}", iter, InputParts.size());

            const int num_inputs = (int)InputParts.size();
            // Workers write to separate slots. Compact by input index, not completion order.
            if (results.size() < InputParts.size()) results.resize(InputParts.size());
            auto process_mesh_part = [&](int p, PartitionWorkspace &workspace) {
                auto &scratch = workspace.clip;
                random_engine.seed(params.seed);
                if (p % (num_inputs / 10 + 1) == 0)
                    logger::info("Processing [{:.1f}%]", p * 100.0 / num_inputs);

                auto &slot = results[p];
                slot.pos.Clear();
                slot.neg.Clear();
                slot.done = slot.searched = slot.reused = false;
                Model &pmesh = InputParts[p];
                Model &pCH = slot.pos;
                auto *cut = cuts && input_ids[p] >= 0 ? &cuts->nodes[input_ids[p]] : nullptr;
                bool known_score = cut && cut->state != CachedCut::Unscored;
                double h;
                if (known_score)
                    h = cut->score;
                else
                {
                    pmesh.ComputeAPX(pCH, params.apx_mode, workspace.mcts.hull.ordered);
                    h = ComputeHCost(pmesh, pCH, workspace.scoring, params.rv_k, params.resolution);
                    if (cut && std::isfinite(h))
                    {
                        cut->state = CachedCut::Scored;
                        cut->score = h;
                    }
                }

                slot.score = h;
                Plane bestplane;
                bool split = false;
                if (h > params.threshold)
                {
                    if (cut && cut->state >= CachedCut::NoCut)
                    {
                        slot.reused = true;
                        split = cut->state == CachedCut::Split;
                        if (split)
                        {
                            bestplane = Plane(cut->plane[0], cut->plane[1], cut->plane[2], cut->plane[3]);
                            bestplane.pFlag = cut->three_points;
                            if (bestplane.pFlag)
                            {
                                bestplane.p0 = cut->plane_points[0];
                                bestplane.p1 = cut->plane_points[1];
                                bestplane.p2 = cut->plane_points[2];
                            }
                        }
                    }
                    else
                    {
                        slot.searched = true;
                        if (known_score)
                        {
                            // An unvisited cut must begin with the same RNG state as a cold search.
                            pmesh.ComputeAPX(pCH, params.apx_mode, workspace.mcts.hull.ordered);
                            ComputeHCost(pmesh, pCH, workspace.scoring, params.rv_k, params.resolution);
                            known_score = false;
                        }
#ifdef COACD_EXPERIMENTAL_HULLS
                        if (hull_experiment::selection.count) ++hull_experiment::selection.searches;
#endif
                        split = FindMctsCut(pmesh, params, bestplane, scratch, workspace.mcts);
                        if (cut && cut->state == CachedCut::Scored)
                        {
                            if (!split) cut->state = CachedCut::NoCut;
                            else
                            {
                                // Side tests can use Clip's three-point representation, not only coefficients.
                                cut->state = CachedCut::Split;
                                cut->plane = {bestplane.a, bestplane.b, bestplane.c, bestplane.d};
                                cut->three_points = bestplane.pFlag;
                                if (cut->three_points) cut->plane_points = {bestplane.p0, bestplane.p1, bestplane.p2};
                            }
                        }
                    }
                }
                if (!split)
                {
                    if (known_score) pmesh.ComputeAPX(pCH, params.apx_mode, workspace.mcts.hull.ordered);
                    slot.done = true;
                    return;
                }
                slot.pos.Clear();
                if (!Clip(pmesh, slot.pos, slot.neg, bestplane, scratch))
                {
                    logger::error("Wrong clip proposal!");
                    throw runtime_error("Wrong clip proposal!");
                }
#ifdef COACD_EXPERIMENTAL_HULLS
                if (hull_experiment::selection.count) ++hull_experiment::selection.applied_splits;
#endif
            };

#if defined(_OPENMP)
            #pragma omp parallel default(none) shared(num_inputs, process_mesh_part)
            {
                PartitionWorkspace workspace{};
                #pragma omp for
                for (int p = 0; p < num_inputs; p++)
                    process_mesh_part(p, workspace);
            }
#elif defined(WITH_STD_THREADS)
            unsigned int num_threads = std::thread::hardware_concurrency();
            if (num_threads == 0) num_threads = 4;
            num_threads = std::min(static_cast<unsigned int>(num_inputs), num_threads);

            std::vector<std::thread> threads;
            threads.reserve(num_threads);
            std::vector<std::exception_ptr> exceptions(num_threads);
            int chunk_size = (num_inputs + num_threads - 1) / num_threads;

            for (unsigned int t = 0; t < num_threads; ++t)
            {
            	threads.emplace_back([t, chunk_size, num_inputs, &process_mesh_part, &exceptions]() {
                    try {
                        int start_idx = t * chunk_size;
                        int end_idx = std::min(start_idx + chunk_size, num_inputs);
                        PartitionWorkspace workspace{};
                        for (int p = start_idx; p < end_idx; ++p)
                            process_mesh_part(p, workspace);
                    } catch (...) {
                        exceptions[t] = std::current_exception();
                    }
            	});
            }
            for (auto& th : threads)
            {
            	if (th.joinable()) th.join();
            }
            for (auto& exc : exceptions)
            {
                if (exc)
                {
                    std::rethrow_exception(exc);
                }
            }
#else
            for (int p = 0; p < num_inputs; p++)
                process_mesh_part(p, partition_workspace);
#endif
            next_parts.clear();
            next_ids.clear();
            auto child_id = [&](int p, int side) -> int {
                int id = input_ids[p];
                if (id < 0 || cuts->nodes[id].state != CachedCut::Split) return -1;
                int child = cuts->nodes[id].children[side];
                if (child < 0 && cuts->nodes.size() < CutCacheLimit)
                {
                    child = static_cast<int>(cuts->nodes.size());
                    cuts->nodes[id].children[side] = child;
                    cuts->nodes.emplace_back();
                }
                return child;
            };
            for (int p = 0; p < num_inputs; p++)
            {
                auto &slot = results[p];
                if (cuts)
                {
                    cuts->searched += slot.searched;
                    cuts->reused += slot.reused;
                    if (slot.score > params.threshold)
                        cuts->output.threshold_end = std::min(cuts->output.threshold_end, slot.score);
                    else if (slot.score > cuts->output.threshold_begin)
                        cuts->output.threshold_begin = slot.score;
                }
                if (slot.done)
                {
                    parts.push_back(std::move(slot.pos));
                    if (params.merge) pmeshs.push_back(std::move(InputParts[p]));
                    continue;
                }
                if (!slot.pos.triangles.empty())
                {
                    next_parts.push_back(std::move(slot.pos));
                    if (cuts) next_ids.push_back(child_id(p, 0));
                }
                if (!slot.neg.triangles.empty())
                {
                    next_parts.push_back(std::move(slot.neg));
                    if (cuts) next_ids.push_back(child_id(p, 1));
                }
            }
            logger::info("Processing [100.0%]");
            InputParts.clear();
            InputParts.swap(next_parts);
            input_ids.swap(next_ids);
            iter++;
        }
        const auto finalize_start = std::chrono::steady_clock::now();
        if (params.merge)
            MergeConvexHulls(pmeshs, parts, params, partition_workspace.scoring, partition_workspace.mcts.hull.ordered,
                              0.01, cuts ? &cuts->output : nullptr);
#ifdef COACD_PROFILE_PHASES
        const auto after_merge = std::chrono::steady_clock::now();
#endif

        if (params.decimate)
        {
            if (cuts)
            {
                for (const auto &part : parts)
                {
                    if (part.points.size() > size_t(params.max_ch_vertex))
                    {
                        // A different active cap can take a different number of collapse steps.
                        cuts->output.vertex_min = cuts->output.vertex_max = params.max_ch_vertex;
                        break;
                    }
                    cuts->output.vertex_min = std::max(cuts->output.vertex_min, (int)part.points.size());
                }
            }
            DecimateConvexHulls(parts, params, partition_workspace.mcts.hull.ordered);
        }

        if (params.extrude)
            ExtrudeConvexHulls(parts, params, partition_workspace.mcts.hull.ordered);
#ifdef COACD_PROFILE_PHASES
        const auto phase_end = std::chrono::steady_clock::now();
        using Milliseconds = std::chrono::duration<double, std::milli>;
        std::fprintf(stderr, "phase_ms\tpartition\t%.3f\tmerge\t%.3f\tpost\t%.3f\n",
            Milliseconds(finalize_start - partition_start).count(),
            Milliseconds(after_merge - finalize_start).count(),
            Milliseconds(phase_end - after_merge).count());
#endif
        if (cuts)
        {
            using std::chrono::duration_cast;
            using std::chrono::milliseconds;
            cuts->partition_ms = static_cast<uint32_t>(duration_cast<milliseconds>(finalize_start - partition_start).count());
            cuts->finalize_ms = static_cast<uint32_t>(duration_cast<milliseconds>(std::chrono::steady_clock::now() - finalize_start).count());
        }

#if defined(_OPENMP)
        end = omp_get_wtime();
        logger::info("Compute Time: {}s", double(end - start));
#elif defined(WITH_STD_THREADS)
        auto end_time = std::chrono::steady_clock::now();
        std::chrono::duration<double> diff = end_time - start_time;
        logger::info("Compute Time: {}s", diff.count());
#else
        end = clock();
        logger::info("Compute Time: {}s", double(end - start) / CLOCKS_PER_SEC);
#endif
        logger::info("# Convex Hulls: {}", (int)parts.size());
    }
}
