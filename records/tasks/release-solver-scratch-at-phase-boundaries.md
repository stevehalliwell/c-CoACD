---
"id": "01a28218-d85b-7ee3-8c7e-ce09215968f0"
"name": "release-solver-scratch-at-phase-boundaries"
"created_at": "2026-12-17T03:43:16.059Z"
"desc": "Measure live scratch at solver phase boundaries; test releasing partition-only storage before merge and merge-only storage before postprocessing."
"tags": []
"status": "todo"
"priority": 0
"depends_on": ["tasks/arena-back-remaining-solver-stages","tasks/check-packed-merge-indexing"]
---
## Outcome

Measure live solver memory. End partition-only scratch before merging and merge-only scratch before decimation/extrusion. Share ownership by lifetime, not by source-file boundary.

## Technical contract

- Keep Clip backing, MCTS tree/mesh rows, trial QuickHull storage, and frontier/result slots local to partition. Retain ordered hull backing and scoring for merge. Retain merge source parts through their last score. Release merge source parts and scoring before postprocessing. Output meshes and scored cut cache keep their current owners.
- Preserve serial default, partition barrier and mutation order, ordered output, ranges, caller RNG, statuses, failure cleanup and installed C/C++/CLI interfaces. Optional threaded runtime stays deferred. No new arena or growth/retention policy, no cap callback changes, no SI changes.
- Later candidates, not this slice: share trial/ordered hull backing only if live overlap justifies it. Clip/CDT require disjoint live spans through cap emit and output growth. Measure merge mesh copies before considering a segmented scoring view. Do not collapse existing borrowed-row kernel seams.

## Acceptance

1. Pin code baseline `a4a588b`. Measure live requested heap payload and per-phase high water before/after partition handoff and merge cleanup, with the same diagnostic on both builds. Distinguish OS peaks, ordinary heap requests, arena suballocations, and spills; do not infer unmeasured quantities. Preparation entry/exit provides a reference. Run clean timing separately, after exactness passes.
2. Partition-only storage no longer contributes to merge live payload. Merge-only storage no longer contributes to postprocessing live payload. Ordered hull scratch keeps reuse; allocation requests do not increase in frozen runs. Examine actual peak placement rather than promise lower process peak.
3. Match frozen teapot, Voronoi frame, Menger and controls on ordered hulls, fit and probes. Compare prepared/cached ranges and RNG, no-merge and active finalization. Exercise shortage/recovery or existing failure checks. Check Windows Debug/ReleaseFast and Linux serial; do not treat diagnostic timing as clean timing.

## Baseline evidence

`build/bench/post-arena-correctness/bench-and-arena-review.md`: ordinary requests 4,560 / 4,282 / 9,825 and cumulative requested bytes 62,057,418 / 197,367,226 / 600,611,092 for teapot / frame / Menger. Prior Linux/Windows output and ABI gates passed. Raw data and new phase-release evidence stay under ignored `build/bench/`.
