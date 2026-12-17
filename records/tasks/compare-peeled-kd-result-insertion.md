---
"id": "01a282ac-e2bf-7349-8247-b29b75c12bfa"
"name": "compare-peeled-kd-result-insertion"
"created_at": "2026-12-17T06:24:58.047Z"
"desc": "Move the capacity branch out of the ordered KD insertion shift loop and test exact replay before any solver timing or adoption."
"tags": []
"status": "done"
"priority": 0
"depends_on": ["tasks/replay-packed-kd-result-order"]
---
## Outcome

Test eliminating the per-shift capacity branch from ordered KD insertion without changing traversal or result layout.

## Technical contract

- Baseline `819e2fe` (solver from `de99e87`). Inspect Windows `znver4` `-O3` assembly. The face pass calls the generic `kd_nearest`; baseline insertion still tests the destination rank against capacity inside the shift loop.
- Candidate peels the first comparison for a full list. If the new distance is not strictly lower than the worst retained row, return. Otherwise start shifting in bounds at `limit - 1`. A nonfull list starts at `count`. Keep the same strict comparison, row moves, ties, cutoff timing and FP expressions. No scratch, layout, or traversal change.
- Test the isolated candidate under ignored `build/` first. User approved keeping the simpler shift loop despite the replay missing the original threshold of 2% Menger improvement in both runs. Verify the production change against the same exactness requirements.

## Acceptance

- Compare assembly and verify the capacity check moved outside the loop. Require exact ordered IDs and squared-distance bits on all captured merge queries and directed edge cases. Run the existing score suite if advancing to solver timing.
- Report interleaved isolated runs and clean cold wall and CPU separately. Require exact ordered hulls, fit and probes on the frozen cold corpus. Do not claim a speedup from an instruction count alone.

## Result

Keep the peeled insertion. It adds one body line excluding the comment and removes the capacity branch from the shift loop. Replay did not meet the original performance gate:

- Teapot: 1,198.03 → 1,207.32 ns/query (+0.77%); repeat −2.12%.
- Frame: 780.49 → 761.20 ns/query (−2.47%); repeat +0.91%.
- Menger: 1,201.76 → 1,191.53 ns/query (−0.85%); repeat 1,180.23 → 1,155.65 ns/query (−2.08%). Candidate faster in four of six paired blocks in each process, but paired changes range from −6.51% to +2.93%.

Medians from Windows `znver4` Zig 0.17 `-O3`, six ABBA/BAAB blocks per fixture in each of two processes. Host load snapshots: 23% before, 10% after.

One interleaved clean cold block per fixture after adoption. In teapot/frame/Menger order: wall −0.66% / −1.79% / −1.39%; process CPU −1.88% / −1.58% / −0.73%. Host load snapshots: 8% before, 6% after. One block is not a sustained speedup claim.

## Checks

- All 241,102 captured queries match ordered IDs and distance bits before and after timing in both processes. Directed empty, short, tied and distant cases pass.
- Candidate `zig build test-deps-score -Doptimize=ReleaseFast -Dcpu=znver4`: 11/11 build steps. Score contract, neighbors, fixed scratch and recovery pass.
- Checkpoint capture patch reapplies and builds 7/7; teapot matches original capture bytes and frozen case/probe rows.
- Production Windows ReleaseFast `test build-bench`: 87/87 build steps. Clean cold teapot, Voronoi frame and Menger match frozen ordered hulls, fit and probes.
- Evidence under `build/bench/kd-insert-peel/`: `baseline.s`, `candidate.s`, `peeled-insert.patch`, `timing-summary.tsv`, `directed.log`, `adoption-fast.log`, and `adoption-cold/summary.json`. Candidate patch applies to `819e2fe`.

## Next experiment

Move from insert micro-tuning to the traversal hot path. Use the same replay and keep split order, axis-bound arithmetic, leaf cutoff, and row order exact. Inspect branch/frame costs before picking a variant.
