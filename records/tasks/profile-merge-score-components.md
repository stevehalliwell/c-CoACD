---
"id": "01a2828a-da69-7385-b0cb-ec46b0ca153a"
"name": "profile-merge-score-components"
"created_at": "2026-12-17T05:47:47.689Z"
"desc": "Attribute merge ComputeHCost time to volume, sampling, KD tree build, and directed distance queries without changing production scoring."
"tags": []
"status": "done"
"priority": 0
"depends_on": ["tasks/measure-merge-source-copy-cost"]
---
## Outcome

Find the part of merge scoring worth optimizing, without changing scratch ownership or geometry.

## Technical contract

- Compare with `f22ed01` (solver from `de99e87`). Measure merge-only `ComputeHCost` in an ignored serial diagnostic snapshot. Time volume, sampling, tree build/growth, and both directed scoring passes. Measure KD lookup and subsequent face evaluation on a rotating 1-in-127 sample, not every query.
- Count score calls, source/hull sample rows, directed queries, sampled face tests, and repeated face IDs actually evaluated for a sampled query. Timing does not show that a candidate optimization preserves KD order, ties, numerical fallbacks, or RNG.
- Preserve operation order, settings, ownership and cleanup. No production scoring change, peak target, or threaded runtime check.

## Acceptance

- Match frozen teapot, Voronoi frame, and Menger ordered output, fit and probes. Repeat diagnostic counts. Reconcile scoring calls with the prior merge copy counts, and directed query counts with the opposite tree's sample arrays.
- Report coarse and sampled timings separately. Identify the next bounded performance experiment rather than adopt a change on attribution alone.

## Result

The two directed distance passes dominate merge scoring. In teapot/frame/Menger order, median `ComputeHCost` time was 820.60 / 46.33 / 9,613.47 ms. Coarse component medians in the same order:

- Volume: 2.38 / 0.74 / 27.95 ms.
- Surface sampling: 36.07 / 7.38 / 392.11 ms.
- KD tree build and backing growth: 48.86 / 2.59 / 665.64 ms.
- Hull queries against source mesh: 361.44 / 17.22 / 2,158.83 ms.
- Source mesh queries against hull: 371.69 / 18.41 / 6,368.34 ms.

The rotating sample attributes 83–93% of measured query-body time to ordered KD lookup, not the subsequent face evaluation. Menger performed 7,044,367 mesh-to-hull queries; sampled lookup share was 92.82%. The sample visited 55,914 faces for 55,476 mesh-to-hull queries (1.008 per query), with only 361 repeated evaluations. Repeated face IDs are not a priority on this evidence. Samples include clock overhead and are ratios, not uninstrumented timings.

## Next experiment

Target ordered 10-neighbor lookup, starting with mesh-to-hull. Count descent/pruning, leaf point checks, and full-list insertion attempts, then benchmark a local change that preserves FP grouping, tie order and returned neighbor IDs/distances. One candidate is replacing the leaf's stale worst-distance gate with a live one to avoid insert attempts that cannot enter the full list. Measure before adopting; loading the live value for every point can cost more than it saves. Keep the historical witness prototype separate: earlier replay did not prove a general floating-point skip, and it used the old tree.

## Checks

- Windows serial `znver4` ReleaseFast diagnostic build 7/7. Frozen ordered hulls, fit, and collision probes exact in two interleaved blocks against the phase-only binary. Counts repeated exactly: 203 / 17 / 815 scores, matching the copy probe. Both direction query totals match the opposite side's sample counts. Sampled counts and duplicate counts repeat.
- CPU load snapshots 41% and 74%. Use diagnostics for attribution only; no production speed claim, Linux timing, or optional threaded runtime check. No production code changed.
- Evidence: `build/bench/merge-score-components/{score-components.tsv,directed-samples.tsv,cold/summary.json,score-probe.patch}`. Patch applies to `f22ed01`.
