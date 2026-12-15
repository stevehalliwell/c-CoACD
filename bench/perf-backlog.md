# Remaining performance experiments

Proposed work order. Keep exact ordered hull bytes as the default. Keep allocation-only wins when retained memory and spill costs are acceptable; do not count them as speed wins. [Experiment log](perf-experiments.md) records completed and deferred trials.

A faster KNN kernel is not a 100× path. In the [split diagnostic](perf-experiments.md#48--split-hausdorff-work-and-verify-copy-removal), making the measured KNN scope free would cap that isolated cold-run gain at about `1.47×` for body, `1.60×` for Menger, and `1.04×` for Voron. These are work-budget estimates from instrumented runs, not native timing claims. Search pruning can remove work across several stages at once. If exact pruning cannot get near budget, compare changed algorithms under separate quality gates.

## 1. Establish the budget

- **Direct fork comparison (done for `26d5b41`).** Native ABBA vs the [original Zig/C99 fork](perf-experiments.md#54--direct-comparison-with-the-original-zigc99-fork) measured `2.26×–2.65×` cold on torus, teapot parts, and public repaired meshes. Keep `876b779` as the historical performance-branch baseline. Re-run the direct comparison at meaningful checkpoints. Never add isolated gains.
- **Separate end-to-end costs.** Measure C ABI cold, preparation, prepared, cut-fill, cut-warm, and packing. Check CLI and C geometry parity at explicit matching settings before drawing conclusions across them. Run an identical-build bracket when timing ranges drift.
- **Refresh the work budget.** Count candidate cuts, clip/hull work, KD queries and visited nodes, merge pairs, and bytes per stage. Rank costs by fixture and mode, not one global average. Time uninstrumented binaries for speed claims. Convert each baseline into a 100× time budget. If an unavoidable stage already exceeds it, name the constraint instead of multiplying unrelated speedups.

## 2. Remove exact work before optimizing kernels

- **Hausdorff/KNN pruning.** Count how many directed sample queries can be skipped using a conservative geometric bound that proves the sample cannot raise the running maximum. Preserve the nearest-sample fallback, floating-point boundary cases, and ordered ten-neighbor tie behavior. A nearby triangle alone is not a witness; show it belongs to the selected neighbors, or prove a bound that covers every possible selected set. Replay bound decisions against the current scorer before integration. Start with body and Menger; Voron is not KNN-bound.
- **Cut search pruning.** Count candidate rejections by stage. Test tighter admissible bounds before clipping, hull construction, or scoring. Reject only when the reference cannot select that candidate; keep tie priority and RNG consumption. Log work removed on body, repaired Voron, and Menger. Do not retry stable-part rollout memoization without evidence of reuse across the proposed keys.
- **Warm replay.** Measure how much work remains in replay clipping, mesh/hull reconstruction, merge, and output packing. Test retaining selected split geometry or deterministic replay fragments behind a byte budget. Measure fill cost, retained bytes, reuse over a threshold sweep, and exact warm output. Try merge reuse only where measured key overlap is enough to pay for it; same-threshold reuse must be compared against direct final-output lookup.
- **Preparation.** Count BVH node pairs and exact triangle checks on the repaired meshes. Test pairwise traversal that avoids redundant work while preserving the rejection predicate, including shared features and degeneracies. Report preparation alone and cold. Never skip manifold validation on a cold call.

Run the KNN and cut-search count-only tests first. Drop a trial before implementation if the maximum removable work cannot materially change the fixture budget.

## 3. Make measured hot work cheaper

- **KD layout and batching.** Replay ordered neighbors on captured or generated query distributions. Compare contiguous node/index and point layouts, then batched scalar and SIMD traversal or leaf distance evaluation. Preserve same-type arithmetic, reduction and tie order, and tails. Inspect emitted code. Require a whole-solve gain, not just a query microbenchmark. Do not start with segment-length reuse: face tests were smaller than KNN traversal in the last split profile.
- **Clip, CDT, and QuickHull.** On Voron and Menger, split costs into cap input, triangulation, topology filtering, hull build, and hull emission. Test reusable CDT containers and exact allocation-free fast paths only for inputs whose existing cap topology and ordering can be reproduced. Measure remaining QuickHull face/point-list churn before changing layout again. Keep a fallback for other polygons, degeneracies, and unusually large inputs.
- **Deterministic parallel solve.** Benchmark current standard-thread mode, then test persistent workers or batching if scheduling overhead warrants it. Check exact outputs across worker counts, RNG isolation, cache ownership, worker peak memory, and small jobs. Report latency and batch throughput separately. Do not compare threaded candidate with serial baseline as an algorithm-only gain.
- **Reserve and commit.** Finish the detached KD prototype. Test page commitment, reset, exhaustion and commit-failure fallback, release, and multiple workers. Measure virtual reservation, committed bytes, spill, and process peak separately. Compare with current growable backing. Only then consider sharing backing with clip, scoring, and CDT using explicit lifetime boundaries. This is memory work, not the main 100× path.

## 4. Investigate a higher-ceiling algorithm only as a separate track

- **Quality gates first.** Add feature probes and calibrate fit limits before seeing candidate results. Include Voron thin features and Menger through-holes, plus unchanged-input controls, Spot, and held-out private fixtures. Record which features must remain clear or blocked. Keep PaMO repair time and repaired-vs-original quality separate from CoACD solve speed. Review licenses before publishing derivatives or reports.
- **Search breadth and proxy ranking.** Compare cheaper candidate generation, coarse-to-fine scoring, adaptive sample budgets, and deterministic shortlist rescoring. These can change selected cuts even if final candidate scores use the reference scorer. Grade quality separately; do not merge them into exact mode as a transparent optimization.
- **Alternative decomposition.** Only if the measured exact budget remains out of reach, run a bounded comparison of alternative partitioning or a hierarchy that amortizes many thresholds. Require end-to-end timing, predeclared quality gates, memory and fill costs, and a holdout. Benchmark a changed algorithm as a distinct mode. No default or ABI change is implied.
- **Final-output lookup.** Measure an already-baked result as a separate product mode if repeated identical requests matter. Key on mesh, all effective settings, and solver version. Measure misses, invalidation, copy/packing, and bytes. Do not call a lookup a 100× decomposition.

## Parked unless new evidence changes the cost

Borrowed KD point views, fixed-size KNN result set, face-plane cache, adjacent repeated triangle check, volume floor, cut border grid, flat cap table, refinement mesh slots, Bullet pool, small CDT flip stack, and stable-part rollout memoization. See [the log](perf-experiments.md) for why. Reopen allocation-only variants if a measured reduction supports backing consolidation without undue retained memory; do not rerun unchanged speed tests.
