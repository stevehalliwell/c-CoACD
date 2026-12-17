---
"id": "01a282e6-f77b-70e4-bcff-746b30c1f8c9"
"name": "compare-kd-frame-stack-cursor"
"created_at": "2026-12-17T07:28:24.443Z"
"desc": "Test a pointer cursor for the existing KD search frame stack to avoid reconstructing a frame address from depth across search phases."
"tags": []
"status": "done"
"priority": 0
"depends_on": ["tasks/adopt-kd-sibling-frame-snapshots"]
---
## Outcome

Test keeping the next-free frame pointer rather than an integer depth in KD queries. Baseline `aaed212` already uses self-contained sibling snapshots.

## Technical contract

- Baseline Windows `znver4` assembly multiplies depth by the 120 B shared frame stride at entry to descent and backtracking. A cursor can carry the current frame address directly.
- Start at the frame base. Push at the current cursor and advance; pop only above the base and decrement before reading. The successful builder still bounds the same push positions. No arithmetic on an empty span; no read of the one-past cursor. Keep frame type, scratch owner, layout, arithmetic, traversal, insertion and ordered outputs.
- Compare ignored candidate and committed kernel. No production adoption in this task.

## Acceptance

- Inspect clean assemblies for address generation in `kd_nearest`. Require ordered neighbor IDs and squared-distance bits on the real-query replay and directed cases. Compare direct traversal events and check scratch recovery.
- Compare interleaved query-only timing. Gate cold comparisons on at least 2% Menger improvement in both replay runs and no consistent slowdown in the other fixtures. Count changed lines and explain any change in control-flow complexity.

## Result

Keep the integer depth. Cursor replaces four lines with four and leaves the same push/pop control flow. It removes the two frame-stride multiply instructions from `kd_nearest`, but all three fixture medians were slower in both clean replays:

- Teapot: +1.29%, repeat +1.00%.
- Voronoi frame: +1.33%, repeat +4.34%.
- Menger: +0.44%, repeat +1.08%.

Windows `znver4` Zig 0.17 `-O3`, six ABBA/BAAB blocks per fixture and process. Fixture order reversed in the repeat. Candidate slower in 27 of 36 paired blocks. Host load snapshots: 8% before, 12% after. No whole-solver timing or production change.

## Checks

- Trace, clean replay and reverse-order repeat preserve all 241,102 ordered neighbor results and distance bits. Exact branch/leaf visitation, bounds, cutoffs, and sibling decisions; directed cases pass. Trace totals match the previous experiment.
- Candidate `test-deps-score`: 11/11 build steps. Fixed scratch, deep frames, shortage recovery and no fallback pass.
- Evidence: `build/bench/kd-frame-cursor/{cursor.patch,baseline.s,candidate.s,stage-trace.py,trace.tsv,timing-summary.tsv,replay.tsv,replay-repeat.tsv,directed.log}`. Patch applies to `aaed212`.

## Next experiment

Leave frame mechanics alone. Inspect leaf evaluation and compiled ten-neighbor scoring for a larger source of avoidable work before picking another variant.
