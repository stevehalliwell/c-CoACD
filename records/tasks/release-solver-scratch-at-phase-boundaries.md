---
"id": "01a28218-d85b-7ee3-8c7e-ce09215968f0"
"name": "release-solver-scratch-at-phase-boundaries"
"created_at": "2026-12-17T03:43:16.059Z"
"desc": "Measure live scratch at solver phase boundaries; test releasing partition-only storage before merge and merge-only storage before postprocessing."
"tags": []
"status": "done"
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

`build/bench/post-arena-correctness/bench-and-arena-review.md`: ordinary requests 4,560 / 4,282 / 9,825 and cumulative requested bytes 62,057,418 / 197,367,226 / 600,611,092 for teapot / frame / Menger. Prior Linux/Windows output and ABI gates passed.

## Result

`src/process.cpp`: partition returns only ordered hull and score scratch. Its frontier, result slots, Clip, MCTS and trial QuickHull backing die before merge. Source parts and scores die before postprocessing; only ordered hull scratch crosses both boundaries. Thread-local CDT retention is unchanged. Benchmark phase payload diagnostic is opt-in via `-Dcount-cold-new=true -Dprofile-phases=true`; see `bench/README.md`.

## Checks

- Windows ReleaseFast test/install/bench 102/102 and Debug 82/82; Linux ReleaseFast install/build-bench 20/20 plus installed strict C99 shared smoke. Installed headers and all 14 Windows export names/ordinals matched. Four Windows CLI OBJ/WRL scenarios matched.
- Exact frozen hulls, fit and collision probes in clean and counted runs. Linux six case/eight probe rows match. Directed Windows/Linux prepared no-merge replay matches ordered geometry and all cut/cache fields and next RNG values (excluding timings). Non-default and active finalization dumps match. Full stage shortage/recovery tests passed in Windows suites; no optional threaded runtime validation.
- Repeated phase payloads match within each build. In teapot/frame/Menger order, live ordinary C++ payload at merge entry fell by 24.77 / 83.03 / 203.04 MiB; at postprocessing entry by 26.46 / 84.92 / 215.67 MiB. Overall requested-live high water: 27.71/87.05/222.13 MiB before, 27.58/87.05/218.17 MiB after. Ordinary requests and cumulative bytes unchanged in every counted run. No internal arena high-water or spill count inferred. Count-only mode still emits its original rows without phase metrics.
- Clean Windows two interleaved blocks per case. Cold wall medians −0.55%/+0.34%/+2.97%; whole-process CPU −3.06%/−0.49%/+2.44%. Peak working set −1.72%/−0.13%/−2.14%; peak private commit −2.17%/+0.03%/−2.59%. Host load samples 40% and 45%. Menger-only two-block repeat: cold wall −0.93%, CPU +0.21%, working set −2.08%, private commit −2.60%; individual blocks disagree on wall direction and host load samples 22% and 71%. No sustained latency claim or Linux timing claim. No new prepared/warm timing samples.
- Evidence: `build/bench/phase-release/`, especially `live-payload.tsv`, `phase-payload/summary.json`, `clean-cold/summary.json`, `menger-cold-repeat/summary.json`, and `directed.log`.

## Next experiment

The overall requested-live peak is now during partition on this corpus. Trace trial/ordered hull capacity and overlap inside partition before deciding whether to share backing. This slice does not merge those owners or change spill policy.
