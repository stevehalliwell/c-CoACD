---
"id": "01a2875d-0850-73d2-a820-2a99d470cdf2"
"name": "compare-packed-clip-plane-sides"
"created_at": "2026-12-18T04:15:50.864Z"
"desc": "Test one classification per vertex using the existing Clip scratch byte. Keep only an exact cold solve win."
"tags": []
"status": "done"
"priority": 0
---
## Outcome

Test whether classifying each source vertex once per Clip speeds up cold solves on dense repaired meshes. The historical separate side array showed no clear win. This candidate adds no scratch allocation.

## Technical contract

Use upper bits of the existing per-vertex scratch byte for `Plane::Side + 1`; retain the two low output-membership bits. Classify before scanning triangle faces. Do not change plane arithmetic, coplanar winding, border IDs, face order, mesh repair, or solver settings. Keep the experiment isolated until exactness and timing pass.

## Acceptance

- Compare with `965c7ec`. All tested Clip statuses, planes, ordered rows and bounds must match at full precision. Frozen Clip and solver tests pass.
- Compare cold solver wall time in rotated, paired blocks on the resolution-50 repair pilot fixtures and valid-mesh controls. Record process CPU separately. Do not claim repair speedups or compare diagnostic clocks as clean timings.
- Adopt only if repaired fixtures show a repeatable improvement and valid-mesh controls have no material regression.

## Checks

- Adopted in `src/clip.cpp`. Full-precision shadow matched status, plane fields, ordered child rows, and bounds for all 17,612 Clip calls across five fixtures. No Clip decline in this cohort. Classification evaluations dropped from 290,113,806 to 48,386,829 (83.32%). Exact remesh and hull OBJ hashes across reference, shadow, and clean candidate.
- Windows x64 Zig 0.17 ReleaseFast MSVC ABI with OpenVDB 8.2.0. One fresh process per sample. Four pairs per fixture in two rotated blocks. All 20 candidate solver samples beat their paired baseline. Block-start CPU load 4.7–17.2%; no within-block load measurement. Report medians of paired deltas, not sums. Fixed seed 123, samples 1,000, MCTS iterations/nodes 4 each, depth 2. Auto resolution 50 and threshold `.25` for repaired fixtures; Off and `.05` for controls.
- Solver wall median paired change: open cube −10.66% (3,067 to 2,740 ms median), Kettle −7.45% (3,846 to 3,548 ms), KitchenPot −8.90% (1,354 to 1,233 ms), teapot −3.37% (2,038 to 1,968 ms), Spot −2.92% (1,011 to 981 ms). Whole-process CPU median paired change: −6.73%, −5.77%, −3.77%, −3.66%, −1.49%, respectively. No repair-stage speedup claim or extrapolation to other settings.
- Integrated Windows default ReleaseFast and Debug test steps 86/86 each. Opt-in MSVC ABI test/install 99/99. Added unused vertices on both sides to the Clip border fixture; neither is emitted. Workbench cut-axis, worker bridge, and full preview passed. No new fit/clearance claim.
- Local evidence: `build/bench/clip-packed-plane-side/`.
