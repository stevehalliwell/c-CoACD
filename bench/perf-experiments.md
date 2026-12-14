# Solver optimization experiments

Target: 100× where measured. Compare identical input bytes and settings. Keep cold solves, warm scored-cut reuse, and output lookups separate. See [performance plan](perf-plan.md) and [quality gates](README.md#quality-gates).

## 01 — Stack storage for Hausdorff KNN results

Change: replace two 10-entry heap vectors per query with fixed-size zeroed buffers. Keep KNN capacity, candidate and triangle order, fallback, and arithmetic unchanged. Native x64 uses 160 bytes of fixed result storage per query. `dumpbin` on `cost.obj` confirms four static `operator new` call sites inside the two query loops disappeared; remaining allocations are outside that change. No whole-run allocation or peak-memory claim.

Windows x64, Ryzen 5 7600, Zig 0.17 `fast` native. Serial ABBA on cube, L-prism, torus, and teapot body/lid. Two repetitions per batch; medians below use four samples per variant. Spot checked separately with two samples per variant and fixed probes. All six fixtures matched ordered hull bytes across builds and solver/cache modes.

- Teapot body: cold `4,885 → 4,800 ms`; fresh scored cuts `4,846 → 4,917 ms`; warm scored cuts `1,375 → 1,331 ms`.
- Teapot lid: cold `1,614 → 1,598 ms`; warm scored cuts `345 → 339 ms`.
- Torus: cold `463 → 461 ms`; warm scored cuts `60.6 → 58.8 ms`.
- Spot holdout: cold `2,456 → 2,453 ms`; warm scored cuts `500 → 488 ms`.

Both public PaMO derivatives also matched exact hull bytes. Their single candidate samples do not establish a gain: Voron `5,449 → 5,342 ms` cold; Menger `49,836 → 49,754 ms` cold. The three unchanged Menger cold samples spanned `47,777–59,263 ms`.

Cold changes on the expensive fixtures overlap observed variation. No general end-to-end speedup claimed. Static and shared C99 tests passed. Checkpoint the bounded buffers; private repaired-input comparisons are pending. Raw local reports: `build/bench/perf/nn-storage/`.

## Next isolated work removal

- `mcts-dead-work`: stop copying the root mesh into MCTS states and calculating its area, volume, and hull. Reward reads only the existing part scores. Remove a discarded root hull in cut-path refinement. Keep part scoring, tie rules, geometry order, and RNG calls.
- `clip-dead-copy`: remove an unused full input mesh copy from `Clip`. Keep the live input and both output meshes unchanged.

Build and measure independently from the same pre-optimization solver. Compare lid, body, and repaired Voron cold solves, then generated controls and Spot. Once proven, reprofile the reduced path before layout or SIMD changes. Likely larger work-removal leads: reuse the winning split and scores from MCTS rollout selection; reuse exact merge-pair scores across repeated finalization. The latter needs ordered geometry identity, bounded cache storage, and separate warm timing. Neither is a final-output lookup.
