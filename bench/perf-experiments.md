# Solver optimization experiments

Target: 100× where measured. Compare identical input bytes and settings. Keep cold solves, warm scored-cut reuse, and output lookups separate. See [performance plan](perf-plan.md) and [quality gates](README.md#quality-gates).

## 01 — Stack storage for Hausdorff KNN results

Change: replace two 10-entry heap vectors per query with fixed-size zeroed buffers. Keep KNN capacity, candidate and triangle order, fallback, and arithmetic unchanged. Native x64 uses 160 bytes of fixed result storage per query. `dumpbin` on `cost.obj` confirms four static `operator new` call sites inside the two query loops disappeared; remaining allocations are outside that change. No whole-run allocation or peak-memory claim.

Windows x64, Ryzen 5 7600, Zig 0.17 `fast` native. Serial ABBA on cube, L-prism, torus, and teapot body/lid. Two repetitions per batch; medians below use four samples per variant. Spot checked separately with two samples per variant and fixed probes. All six fixtures matched ordered hull bytes across builds and solver/cache modes.

- Teapot body: cold `4,885 → 4,800 ms`; fresh scored cuts `4,846 → 4,917 ms`; warm scored cuts `1,375 → 1,331 ms`.
- Teapot lid: cold `1,614 → 1,598 ms`; warm scored cuts `345 → 339 ms`.
- Torus: cold `463 → 461 ms`; warm scored cuts `60.6 → 58.8 ms`.
- Spot holdout: cold `2,456 → 2,453 ms`; warm scored cuts `500 → 488 ms`.

Both public PaMO derivatives also matched exact hull bytes. Their single candidate samples do not establish a gain: Voron `5,449 → 5,342 ms` cold; Menger `49,836 → 49,754 ms` cold. The three unchanged Menger cold samples spanned `47,777–59,263 ms`. Private gates and raw reports stay local.

Cold changes on the expensive fixtures overlap observed variation. No general end-to-end speedup claimed. Static and shared C99 tests passed. Keep the bounded buffers. Raw local reports: `build/bench/perf/nn-storage/`.

## 02 — Unused MCTS mesh and hull work

Stop copying the root mesh into MCTS states and calculating its area, volume, and hull. Reward reads only the existing part scores. Remove a discarded root hull in cut-path refinement. Keep part scoring, tie rules, geometry order, and RNG calls.

Serial baseline, isolated candidates, baseline replay. Three cold runs per batch. Identical ordered hull bytes on lid, body, repaired Voron, generated controls, and Spot. Times are medians in ms, baseline / candidate / baseline replay:

- Teapot lid: `1,674 / 1,545 / 1,688` (7.7% lower than first baseline).
- Teapot body: `5,090 / 4,668 / 5,053` (8.3% lower).
- Repaired Voron: `4,470 / 3,858 / 4,511` (13.7% lower).

All candidate samples were faster than the fastest unchanged sample for that fixture. Keep. No warm speedup measured. Raw local reports: `build/bench/perf/mcts-dead-work/`.

## 03 — Unused mesh copy in Clip

Isolated removal from the same baseline, same checks. Ordered bytes exact. Cold candidate medians: lid `1,704 ms`, body `5,052 ms`, Voron `4,501 ms`. All within unchanged sample ranges. No speedup claim; removal is cleanup only. Raw local reports: `build/bench/perf/clip-dead-copy/`.

## 04 — Reuse the winning MCTS rollout split

Retain the winning split meshes and scores. Do not clip, build hulls, or score that plane again. Keep strict first-minimum tie order and RNG calls. A nonempty candidate set with no usable cut takes the existing failure path instead of reading an uninitialized plane.

Isolated from experiments 01–03. Same baseline brackets as experiments 02–03. Three cold runs: lid `1,569 ms` (6.3% lower), body `4,724 ms` (7.2% lower), Voron `4,201 ms` (6.0% lower). All candidate samples beat the fastest unchanged sample for that fixture. Ordered hull bytes exact on these fixtures, generated controls and Spot. Generated controls and Spot also matched prepared, fresh and warm modes. Keep. The combined gain is not the sum of isolated results; test the combined build separately. Raw local reports: `build/bench/perf/mcts-winning-split/`.

## Combined checkpoint

Static and shared C99 tests passed. Ordered hull bytes match on the six original fixtures and all repaired timing inputs. Three cold runs per case: lid `1,664 ms`, body `5,089 ms`, Voron `4,249 ms`. Compared with experiment 02's unchanged medians, that is 0.6%, 0.0%, and 4.9% lower. The isolated gains did not add up in this batch. The later public repaired run had `3,677 ms` cold on Voron and `44,049 ms` cold on Menger, one sample each. Repeat against an interleaved baseline before claiming a combined gain.

## Combined profile

Identical sequential instrumentation in the pre-optimization and combined builds. Teapot body and repaired Voron matched ordered bytes against frozen references. Cold call counts, before and after:

- Teapot body: clip `6,901 → 5,974`; hull builds `16,611 → 12,215`; Hausdorff unchanged at `266`.
- Repaired Voron: clip `1,971 → 1,710`; hull builds `4,717 → 3,457`; Hausdorff unchanged at `36`.

The combined warm profile still scored `203` Hausdorff distances on teapot body (`1,352 ms` exclusive) and `17` on repaired Voron (`82 ms`). This is diagnostic, not a speed comparison. Removing search work did not remove finalization scoring. Raw local profiles: `build/bench/perf/profile-unoptimized/` and `profile-combined/`.

## Next checks

- `kdtree-point-view`: let Hausdorff and pair-distance queries borrow existing ordered points instead of allocating and copying them into a second layout. Check cold and warm paths independently.
- Reuse exact merge-pair scores across repeated finalization. Start with hit-rate measurements on repeated thresholds. Any retained cache needs ordered geometry identity, bounded storage, and separate warm timing. It is not a final-output lookup.
