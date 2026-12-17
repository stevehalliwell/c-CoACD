---
"id": "01a282eb-a039-7377-b77b-488f73cbbfeb"
"name": "compare-kd-query-point-snapshot"
"created_at": "2026-12-17T07:33:29.785Z"
"desc": "Test holding query XYZ in KD query state to avoid repeated coordinate loads during leaf distance evaluation."
"tags": []
"status": "done"
"priority": 0
"depends_on": ["tasks/compare-kd-frame-stack-cursor"]
---
## Outcome

Test an inline XYZ snapshot in `KdQuery` instead of a pointer. Baseline `625f362` uses the sibling-frame traversal. Its compiled leaf loop reloads all three query coordinates per tested point. The previous Menger sample averaged about 80 point tests per mesh-to-hull query.

## Technical contract

- Snapshot XYZ into the local query state after the zero-limit and empty-tree exits. Read that snapshot for initial bounds, split tests, and leaf distances. Do not change tree rows, float expressions, cutoff timing, ties, result order, scratch owners, or public interfaces.
- All in-tree `kd_nearest` callers pass a read-only query row disjoint from writable results and scratch. Candidate assumes that existing call pattern; it is not a general overlapping-buffer contract. Build only in ignored experiment source.

## Acceptance

- Inspect generated leaf-loop loads and implementation size. Use direct traversal trace and clean replay to check ordered IDs and exact squared-distance bits, branch/leaf visits, bound bits, and cutoff decisions. Run the score and scratch checks.
- Interleave two clean query-only runs. Run cold solver comparisons only if Menger improves at least 2% in both and the smaller fixtures do not consistently regress. No production adoption in this task.

## Result

One extra line. The candidate stores XYZ by value instead of retaining a pointer; no added control flow or tree copying. Windows `znver4` Zig 0.17 `-O3` leaf assembly uses three registers for query XYZ instead of three loads per tested point. Register allocation also changes, so do not attribute the entire timing change to those loads.

- Teapot: −2.40%, repeat −1.97%. Candidate faster in 12/12 paired blocks.
- Frame: +0.33%, repeat −1.01%. Mixed paired blocks.
- Menger: −1.39%, repeat −1.45%. Candidate faster in 12/12 paired blocks, but below the 2% cold timing gate.

Six ABBA/BAAB blocks per fixture and process, reverse fixture order on repeat. Host load snapshots 46% before, 40% after. Results show a small repeatable query gain on the larger query sets, not a cold solve speedup. No clean cold run or production change.

## Checks

- All 241,102 captured queries match ordered neighbor IDs and distance bits in both clean runs. Direct trace matches branch/leaf visits, bounds, axis state, cutoffs, and sibling decisions. Trace totals match the cursor baseline. Directed edge cases pass.
- Candidate `test-deps-score`: 11/11 build steps; fixed scratch, deep frames, shortage recovery and no fallback pass.
- Evidence: `build/bench/kd-query-point/{query-point.patch,baseline.s,candidate.s,stage-trace.py,trace.tsv,timing-summary.tsv,replay.tsv,replay-repeat.tsv,directed.log}`. Patch applies to `625f362`.

## Recommendation

Worth review as a one-line increase with no new path and a small repeatable gain. If adopted, document the private non-overlap assumption and verify frozen cold output before checkpointing. Leave the tree, leaf cutoff, and public API unchanged.
