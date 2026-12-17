---
"id": "01a28274-4d17-7e3d-94ce-e959593606d9"
"name": "measure-merge-source-copy-cost"
"created_at": "2026-12-17T05:23:09.719Z"
"desc": "Measure merge pair source-copy traffic and its time share before changing the scoring representation."
"tags": []
"status": "done"
"priority": 0
"depends_on": ["tasks/scope-cdt-scratch-to-partition-worker"]
---
## Outcome

Measure whether removing temporary source mesh copies would help serial solve time enough to justify a borrowed pair view.

## Technical contract

- Baseline `de99e87`. In an ignored diagnostic snapshot, measure the two `MergeMesh` call sites separately. Scoring copies into reusable pair scratch, including pairs later selected. Accepted merges materialize a separate owned source mesh. A pair rejected by the distance gate copies nothing.
- Record calls, logical point/triangle row bytes written, largest score-only copy, and elapsed materialization time. Keep allocator relocation and actual memory-controller traffic distinct from logical row writes. Compare copy time to uninstrumented merge phase and clean solve time; diagnostics do not prove a speedup.
- Preserve algorithms, volume reduction, face order, sampling/RNG, ownership, and outputs. No segmented mesh view, new arena, or peak target in this slice.

## Acceptance

- Compare frozen teapot, Voronoi frame, and Menger in repeated interleaved serial runs. Ordered output, fit and probes match in phase-only and tagged builds. Copy counts and logical bytes repeat; accepted-copy count reconciles with initial/final hull count.
- Report whether source materialization is a meaningful solve-time target on this corpus. Name what dominates the remaining merge time only if measured.

## Result

Do not replace the temporary source union with a borrowed two-mesh view for speed on this evidence. Score-only source copies accounted for less than 0.12% of clean solve wall time on every fixture, using separate uninstrumented solve medians for scale. Copy timings include vector growth when it occurs and timer overhead, not time reading back the staged rows during scoring.

- Teapot: 203 score-only copies, 9,331,248 logical B, 1.77 ms median; 24 published copies, 887,184 logical B. Phase-only merge median 739.28 ms, clean solve 1,731.05 ms.
- Voronoi frame: 17 score-only copies, 3,679,152 logical B, 0.59 ms; 2 published copies, 211,248 logical B. Phase-only merge 53.15 ms, clean solve 1,476.67 ms.
- Menger: 815 score-only copies, 138,604,800 logical B, 21.25 ms; 119 published copies, 17,510,112 logical B. Phase-only merge 9,853.97 ms, clean solve 19,381.18 ms. The clean Menger-only repeat was 17,855.90 ms; the score-copy fraction remains small either way.

Separate stage timers locate the useful target: `ComputeHCost` consumes 95.66% / 83.99% / 98.54% of instrumented merge wall time in fixture order. Distance gating and hull building together account for about 1% on Menger. The phase breakdown does not yet separate volume, sampling, or nearest-face scoring.

## Next experiment

Profile merge `ComputeHCost` before changing it: distinguish volume reduction, surface sampling, KD build, and neighbor/face distance. Keep ordered output and RNG exact. Keep scratch reuse and phase cleanup; do not tune peak memory or replace mesh ownership based on copy volume alone.

## Checks

- Windows serial `znver4` ReleaseFast. Phase-only, copy and stage builds 7/7. Ordered hull hashes, fit, and probes match on all three fixtures in two interleaved copy blocks and one stage block. Copy counts, point/triangle rows, and largest copy repeat exactly. Published counts equal initial minus final hull counts. Each scored copy corresponds to one `ComputeHCost` call.
- Host CPU load snapshots 60% and 56% around the copy runs. Use timing only to identify relative work; do not infer a production speedup, Linux timing, or optional threaded behavior. No production change.
- Evidence: `build/bench/merge-source-copy/{merge-copy.tsv,merge-phase.tsv,merge-stages.tsv,cold/summary.json,stage-cold/summary.json,merge-probe.patch}`. The final copy-and-stage diagnostic patch applies to `de99e87`.
