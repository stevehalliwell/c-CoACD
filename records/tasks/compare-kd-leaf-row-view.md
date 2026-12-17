---
"id": "01a282f4-8a83-70e6-9cc6-07cebb7f7c2c"
"name": "compare-kd-leaf-row-view"
"created_at": "2026-12-17T07:43:14.051Z"
"desc": "Test retaining the borrowed KD point row view and permutation pointer once per query instead of reloading the row stride in the leaf loop."
"tags": []
"status": "done"
"priority": 0
"depends_on": ["tasks/adopt-kd-query-point-snapshot"]
---
## Outcome

Test a local borrowed KD point-row view for leaf lookup. Baseline `9b43906` holds query XYZ by value but reloads tree stride for every tested point in Windows `znver4` leaf assembly.

## Technical contract

- Capture the existing `deps_rows` descriptor and permutation pointer at search entry. Load each permuted ID once in source, use the same ID for point addressing and result insertion. Copy no tree geometry or IDs. Work with arbitrary valid row strides, not just packed XYZ.
- Keep ranges, traversal, float expressions, cutoff snapshot, insertion, frame storage, public interfaces, and scratch lifetimes. Tree descriptor, rows, and permutation already remain read-only during a query. No production adoption in this task.

## Acceptance

- Inspect generated stride addressing and count net lines. Check exact direct traversal and ordered neighbor results on the captured fixtures, plus directed padded-stride and tied cases. Run the score and scratch checks.
- Compare two interleaved query-only runs. Run clean cold solver comparisons only for at least 2% Menger improvement in both runs with no consistent loss on the smaller fixtures.

## Result

Keep the existing leaf lookup. Candidate adds three lines and no branch. It loads the descriptor once, but the compiler spills both stride and permutation pointer and reloads them inside the point loop. Baseline loads stride per point and holds the permutation pointer across each leaf. Retaining the view longer in source did not remove the inner loads.

- Teapot: +4.15%, repeat +2.95% query time.
- Frame: +2.68%, repeat +3.65%.
- Menger: +0.68%, repeat +3.51%.

Windows `znver4` Zig 0.17 `-O3`, six ABBA/BAAB blocks per fixture and process, reverse fixture order on repeat. Candidate slower in 32/36 paired blocks. Host load snapshots 24% before, 2% after. No clean cold run or production change.

## Checks

- Exact trace and ordered neighbors for all 241,102 queries. Branch, leaf, bounds, cutoffs and decisions match. Same totals as the query-point experiment. Directed tied, short, empty, distant and 40 B padded XYZ rows match.
- Candidate `test-deps-score`: 11/11 build steps. Strided scoring, scratch, deep frames and shortage recovery pass.
- Evidence: `build/bench/kd-leaf-row-view/{leaf-row-view.patch,baseline.s,candidate.s,stage-trace.py,trace.tsv,timing-summary.tsv,replay.tsv,replay-repeat.tsv,directed.log}`. Patch applies to `9b43906`.

## Next experiment

Stop local load-hoisting tweaks on the current leaf layout. Quantify rebuild cost and query fan-out before testing leaf-order point packing; packed rows would trade one-time materialization for fewer dependent loads per query.
