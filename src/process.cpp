#include "./process.h"
#include "mcts.h"
#include "config.h"
#include "solver_partition.h"
#include "../public/coacd.h"

#include <algorithm>
#include <chrono>
#include <cmath>
#include <iostream>
#include <stdexcept>
#include <utility>
#include <vector>

#ifdef COACD_PROFILE_PHASE_PAYLOAD
#include "../bench/probes/allocation_scope.h"
#endif

#if defined(WITH_STD_THREADS)
#include <thread>
#include <mutex>
#endif

namespace coacd
{
    thread_local std::mt19937 random_engine;

    struct FinalizationScratch
    {
        HullScratch hull;
        MergeScoreScratch scoring;
    };

    static FinalizationScratch Partition(Model &&mesh, Params &params, CutCache *cuts,
                                         vector<Model> &parts, vector<Model> &part_meshes)
    {
        vector<Model> InputParts, next_parts;
        InputParts.push_back(std::move(mesh));
        vector<int> input_ids, next_ids;
        if (cuts)
        {
            if (cuts->nodes.empty()) cuts->nodes.emplace_back();
            input_ids.push_back(0);
            cuts->searched = cuts->reused = 0;
            cuts->output = {};
        }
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
            solver_partition_row row{};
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
                auto &ordered_hull = MctsOrderedHullScratch(workspace.mcts);
                random_engine.seed(params.seed);
                if (p % (num_inputs / 10 + 1) == 0)
                    logger::info("Processing [{:.1f}%]", p * 100.0 / num_inputs);

                auto &slot = results[p];
                slot.pos.Clear();
                slot.neg.Clear();
                Model &pmesh = InputParts[p];
                Model &pCH = slot.pos;
                auto *cut = cuts && input_ids[p] >= 0 ? &cuts->nodes[input_ids[p]] : nullptr;
                bool known_score = cut && cut->state != CachedCut::Unscored;
                double h;
                if (known_score)
                    h = cut->score;
                else
                {
                    pmesh.ComputeAPX(pCH, params.apx_mode, ordered_hull);
                    h = ComputeHCost(pmesh, pCH, workspace.scoring, params.rv_k, params.resolution);
                    if (cut && std::isfinite(h))
                    {
                        cut->state = CachedCut::Scored;
                        cut->score = h;
                    }
                }

                const auto action = solver_partition_select(h, params.threshold,
                                                            cut && cut->state >= CachedCut::NoCut);
                Plane bestplane;
                bool split = false;
                if (action == SOLVER_PARTITION_REUSE)
                {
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
                else if (action == SOLVER_PARTITION_SEARCH)
                {
                    if (known_score)
                    {
                        // An unvisited cut must begin with the same RNG state as a cold search.
                        pmesh.ComputeAPX(pCH, params.apx_mode, ordered_hull);
                        ComputeHCost(pmesh, pCH, workspace.scoring, params.rv_k, params.resolution);
                        known_score = false;
                    }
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
                slot.row = {h, action, split};
                if (!split)
                {
                    if (known_score) pmesh.ComputeAPX(pCH, params.apx_mode, ordered_hull);
                    return;
                }
                slot.pos.Clear();
                if (!Clip(pmesh, slot.pos, slot.neg, bestplane, scratch))
                {
                    logger::error("Wrong clip proposal!");
                    throw runtime_error("Wrong clip proposal!");
                }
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
                    solver_partition_account(slot.row, params.threshold, &cuts->searched, &cuts->reused,
                                             &cuts->output.threshold_begin, &cuts->output.threshold_end);
                if (!slot.row.split)
                {
                    parts.push_back(std::move(slot.pos));
                    if (params.merge) part_meshes.push_back(std::move(InputParts[p]));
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
#ifdef COACD_PROFILE_PHASE_PAYLOAD
        allocation_probe::phase_payload("partition_exit");
#endif
        // Merge reuses sample capacity, not the partition KD index.
        FinalizationScratch scratch{std::move(MctsOrderedHullScratch(partition_workspace.mcts)), {}};
        if (params.merge) scratch.scoring.samples = std::move(partition_workspace.scoring.samples);
        return scratch;
    }

    void Compute(Model &&mesh, Params &params, CutCache *cuts, vector<Model> &parts)
    {
#ifdef COACD_PROFILE_PHASE_PAYLOAD
        allocation_probe::phase_payload("partition_entry");
#endif
        parts.clear();
        const auto partition_start = std::chrono::steady_clock::now();
#if defined(_OPENMP)
        const double start = omp_get_wtime();
#elif defined(WITH_STD_THREADS)
        const auto start_time = std::chrono::steady_clock::now();
#else
        const clock_t start = clock();
#endif
        std::chrono::steady_clock::time_point finalize_start;
        HullScratch ordered_hull;
        {
            vector<Model> part_meshes;
            auto scratch = Partition(std::move(mesh), params, cuts, parts, part_meshes);
            finalize_start = std::chrono::steady_clock::now();
#ifdef COACD_PROFILE_PHASE_PAYLOAD
            allocation_probe::phase_payload("merge_entry");
#endif
            if (params.merge)
                MergeConvexHulls(part_meshes, parts, params, scratch.scoring, scratch.hull,
                                  0.01, cuts ? &cuts->output : nullptr);
#ifdef COACD_PROFILE_PHASE_PAYLOAD
            allocation_probe::phase_payload("merge_exit");
#endif
            // Postprocessing reuses only the hull backing, not source parts or scores.
            ordered_hull = std::move(scratch.hull);
        }
#ifdef COACD_PROFILE_PHASES
        const auto after_merge = std::chrono::steady_clock::now();
#endif
#ifdef COACD_PROFILE_PHASE_PAYLOAD
        allocation_probe::phase_payload("post_entry");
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
            DecimateConvexHulls(parts, params, ordered_hull);
        }

        if (params.extrude)
            ExtrudeConvexHulls(parts, params, ordered_hull);
#ifdef COACD_PROFILE_PHASE_PAYLOAD
        allocation_probe::phase_payload("post_exit");
#endif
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
        const double end = omp_get_wtime();
        logger::info("Compute Time: {}s", end - start);
#elif defined(WITH_STD_THREADS)
        auto end_time = std::chrono::steady_clock::now();
        std::chrono::duration<double> diff = end_time - start_time;
        logger::info("Compute Time: {}s", diff.count());
#else
        const clock_t end = clock();
        logger::info("Compute Time: {}s", double(end - start) / CLOCKS_PER_SEC);
#endif
        logger::info("# Convex Hulls: {}", (int)parts.size());
    }
}
