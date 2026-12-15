---
"id": "01a27b4f-8ad9-7c36-93fd-c217900fdb93"
"name": "compare-hull-backend-replacement-matrix"
"created_at": "2026-12-15T20:05:40.185Z"
"desc": "Smoke-test independent trial and final hull replacements before timing survivors."
"tags": []
"status": "done"
"priority": 0
---
## Outcome

Test alternative hull backends independently by slot. Result: [retain QuickHull and Bullet](../decisions/retain-original-hull-backends.md). Measured results did not warrant a production swap or consumer build.

## Technical contract

- Compare `baseline`, `box3d`, `qhull`, and `convhull` independently in the MCTS trial slot and the partition/final/merge slot: 16 pairs. Baseline is QuickHull with Bullet fallback for trials, Bullet for final. A declined candidate restores output prefixes and falls back to the original slot. Unexpected errors fail the experiment.
- Only the opt-in serial static benchmark selects backends. Keep shared library and public API unchanged. Use one ReleaseFast executable and a fresh process per pair. Retain raw output locally; do not compare timings from checks with counting enabled.
- First pass: one cold solve per pair on built-in cube, L-prism, and torus. Check finite, indexed, nondegenerate outward triangles with matching reversed edges, existing caps, and collision probes. Count attempts and fallbacks by slot. Report exact ordered bytes separately from smoke success.
- Timing pass: full body fixture and reference probes for selected smoke survivors. Interleave serial baseline and candidate runs. Treat changed ordered bytes as ungraded until collision/fit gates are established. Do not adopt a backend automatically.

## Acceptance

- Each matrix cell has a retained pass, failure, or timeout. Separate never exercised, rejected/fell back, and candidate output emitted.
- All-baseline control matches frozen reference with opt-in selectors built in. Default build does not change behavior.
- Summarize which combinations merit further timing and visual comparison. Keep visualization or consumer variants separate from this experiment.

## Checks

- Control matrix: 14/16 pairs passed all three controls. Two pairs with `convhull_3d` final returned invalid torus hulls. Baseline matched frozen cube, L-prism, and torus bytes.
- Body screen: five alternatives plus baseline. All passed geometry and probes. Only Box3D final passed zero-delta fit without exact bytes. It declined 241/298 calls.
- Body timing: ABBA then BAAB, four observations each, diagnostics off. Baseline 4.061 s median (3.870–4.175 s); Box3D final hybrid 4.031 s (3.961–4.195 s). All runs met their quality gates and repeated their ordered hashes. No speedup claim.
- ReleaseFast default 20/20, opt-in 22/22 Zig build steps. Invalid selector and smoke-without-cold flags rejected. Raw artifacts and source hashes under `build/bench/hull-research/`.
- [Offline report](../../reports/hull-replacement-matrix.html): static checker passed; offline Chromium exercised keyboard and anchor navigation, history, progress, theme, desktop/mobile layout, JS-disabled content, and print. No HTTP(S) requests or page errors observed. No consumer builds. Visual exports tracked separately in `tasks/export-hull-backend-comparisons`.
- Follow-up body attribution: all six configurations had 11,079 trial requests, 5,974 clips, 31 cut searches, and 31 applied splits. With Bullet final fixed, trial adapter wall time was 1.038 s QuickHull, 2.383 s Box3D hybrid, 7.787 s Qhull, and 16.542 s `convhull_3d` hybrid. Includes copying and fallback. All six outputs matched their original screen. Diagnostic single runs, not a general speed ranking. Raw files: `build/bench/hull-research/body-attribution/`.
