#include "process.h"
#include "hull_workspace.h"

#include <algorithm>
#include <cmath>
#include <vector>

#if defined(WITH_STD_THREADS)
#include <thread>
#include <mutex>
#endif

namespace coacd
{
    static void MergeMesh(const Model &mesh1, const Model &mesh2, Model &merge)
    {
        // Output is distinct from both inputs. Keep its capacity for the next pair.
        merge.Clear();
        merge.points.insert(merge.points.end(), mesh1.points.begin(), mesh1.points.end());
        merge.points.insert(merge.points.end(), mesh2.points.begin(), mesh2.points.end());
        merge.triangles.insert(merge.triangles.end(), mesh1.triangles.begin(), mesh1.triangles.end());
        int N = mesh1.points.size();
        for (int i = 0; i < (int)mesh2.triangles.size(); i++)
            merge.triangles.push_back({mesh2.triangles[i][0] + N, mesh2.triangles[i][1] + N, mesh2.triangles[i][2] + N});
    }

    static void MergeHull(const Model &ch1, const Model &ch2, Model &ch, const Params &params,
                          HullScratch &hull, vector<vec3d> &scratch)
    {
        // Stage only the ordered point rows. No borrow survives the hull call.
        // ponytail: keep up to 64 KiB per worker; larger joins stay pair-local.
        constexpr size_t retained_point_limit = (64 * 1024) / sizeof(vec3d);
        const size_t count = ch1.points.size() + ch2.points.size();
        vector<vec3d> burst;
        auto &points = count <= retained_point_limit ? scratch : burst;
        points.clear();
        points.reserve(count);
        points.insert(points.end(), ch1.points.begin(), ch1.points.end());
        points.insert(points.end(), ch2.points.begin(), ch2.points.end());
        ComputeApxPoints(points, ch, params.apx_mode, hull);
    }

    void MergeCH(Model &ch1, Model &ch2, Model &ch, Params &params, HullScratch &hull)
    {
        vector<vec3d> points;
        MergeHull(ch1, ch2, ch, params, hull, points);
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
                vector<vec3d> hull_points;
            };
            PairGeometry serial_pair;
            auto score_pair = [&](size_t a, size_t b, ScoreScratch &scratch, HullScratch &hull_scratch, PairGeometry &pair) {
                MergeHull(cvxs[a], cvxs[b], pair.hull, params, hull_scratch, pair.hull_points);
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
                MergeHull(cvxs[p1], cvxs[p2], cch, params, hull, serial_pair.hull_points);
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
}
