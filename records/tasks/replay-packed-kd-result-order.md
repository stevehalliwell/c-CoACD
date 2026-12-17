---
"id": "01a282a2-664e-72e6-8813-720dfefbb74d"
"name": "replay-packed-kd-result-order"
"created_at": "2026-12-17T06:13:30.830Z"
"desc": "Capture representative merge mesh-to-hull queries and compare a packed ten-slot order with the current ordered KD result list."
"tags": []
"status": "done"
"priority": 0
"depends_on": ["tasks/compare-live-kd-leaf-distance-gate"]
---
## Outcome

Build a reusable replay of real merge mesh-to-hull KD queries. Test moving slot IDs instead of shifting entire result rows.

## Technical contract

- Baseline `3334064` (solver from `de99e87`). Capture each merge hull sample array and a rotating sample of source queries. Retain raw captures under ignored `build/`. Rebuild trees outside replay timing with the baseline builder. Use the same immutable trees and query order for both variants.
- Candidate keeps ten unsorted ID/distance slots and a packed rank order. On a full list, reuse the current worst slot only if the distance is strictly smaller. Compare distances in current rank order; keep the existing order of ties. Emit the original ordered rows after search. Leave tree layout, traversal, leaf cutoff timing, FP expressions, and scratch ownership unchanged.
- Candidate lives in ignored experiment source. Replay tooling lives under `bench/probes/`. No production change or solver speed claim based on isolated timings.

## Acceptance

- Teapot, frame, and Menger capture builds match frozen ordered hulls, fit and probes. Replay matches ordered neighbor IDs and distance bits for all captured queries plus directed empty/short/tied fixtures.
- Interleave clean query-only timing in one process, with no capture, tree construction, or exactness checks in timed batches. Report per-fixture variation. Run clean solver comparisons only if isolated results justify them.

## Result

Keep the current ordered result rows. The packed rank list passed exactness but was slower in both replay runs. In teapot/frame/Menger order:

- 203 / 17 / 815 tree groups; 13,112 / 750 / 227,240 queries. Capture size 6,856,168 / 536,056 / 60,400,624 B.
- Windows `znver4` Zig 0.17 `-O3` query medians 1,102.5 / 738.1 / 1,101.1 ns baseline and 1,118.4 / 766.3 / 1,117.4 ns candidate: +1.44% / +3.82% / +1.48%. Repeat +2.67% / +2.90% / +2.35%. Menger candidate slower in every paired block across both runs. Host load snapshots 29% and 12% before/after the pair of replay runs.

Fewer row writes did not pay for the indirect rank lookups and final gather in this implementation. That is a candidate result, not proof that all alternative result layouts are slower. No candidate solver timing or adoption.

## Checks

- Capture builds 7/7. Both capture variants match frozen hulls, fit, probes and emit byte-identical files. Capture patch is serial-only and requires a new output path.
- Two clean replay processes, six ABBA/BAAB blocks per fixture in each. All 241,102 queries per pass match ordered IDs and squared-distance bits before and after timing. Directed empty, short, tied sample groups and very distant query checks passed. Help, missing input, and empty capture handling checked.
- No production code, scratch policy, installed API, Linux timing, or threaded runtime changes. Reusable capture patch, writer, and replay documented in `bench/README.md`.
- Evidence: `build/bench/kd-result-order/{replay.tsv,replay-repeat.tsv,packed-result-order.patch}`. Candidate patch applies to `3334064`. Raw captures stay ignored.

## Next experiment

Use the replay before making any new solver variant. Inspect the compiled ten-neighbor path for a narrower traversal or insertion improvement that keeps sorted rows and the same search order. Require an isolated win before repeating whole-solver timing.
