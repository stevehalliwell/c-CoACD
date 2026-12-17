---
"id": "01a282d9-1698-7e6c-ba73-ee4897bad7bf"
"name": "compare-kd-sibling-frame-snapshots"
"created_at": "2026-12-17T07:13:14.904Z"
"desc": "Test KD traversal with one self-contained frame per deferred sibling and no restore-only pop, preserving visitation and ordered results."
"tags": []
"status": "done"
"priority": 0
"depends_on": ["tasks/compare-peeled-kd-result-insertion"]
---
## Outcome

Test a deferred sibling frame that removes restore-only stack steps. Baseline `1e29077` includes peeled insertion.

## Technical contract

- Current search pushes the far branch with one updated axis, its previous value, and a restore flag. It retains a restore-only frame after accepting the far branch. The candidate snapshots all three axis bounds for the sibling, pops on the accept/prune decision, and copies the sibling's axis state only if descending.
- A split reads the same axis state; compare `bound + cut - prior` with the same grouping and cutoff. Keep tree layout, visitation, leaf cutoff snapshot, ties, scratch ownership, and result writes. A pending sibling owns its full axis state, so later restores are not needed. The live stack cannot grow beyond the original active depth.
- Keep experiments under ignored `build/`. Both replay objects use the same frame union definition and allocation. No production change in this task.

## Acceptance

- Compare traversal traces for branch bounds, leaf ranges, and sibling decisions. Check exact ordered IDs and squared-distance bits on the captured queries and directed cases. Compare clean interleaved query-only runs, then run clean cold solver checks only for a consistent win: Menger at least 2% in both runs and no repeatable slowdown on the other fixtures. Report timing separately from diagnostic traces.

## Result

Self-contained sibling frames remove restore-only pops, preserve traversal, and improve isolated query time. On Windows `znver4` Zig 0.17 `-O3`, clean median query time fell 3.54% / 6.85% / 2.45% for teapot / frame / Menger. Repeat in reverse fixture order: 2.51% / 6.72% / 2.93%. Candidate faster in 35 of 36 paired blocks. Host load snapshots 65% before and 5% after the two runs; do not compare absolute times with earlier experiments.

Menger diagnostics: 7,940,756 branch visits, 3,391,619 leaf visits and 3,164,379 accepted siblings. Remove one restore-only pop per accepted sibling, about 13.9 per Menger query. Pruned siblings and search order unchanged. Search frame remains 48 B; shared frame stride remains 120 B. Benefit is fewer stack steps, not smaller backing.

Clean cold wall across two interleaved blocks per fixture: −0.76% / −0.49% / +0.44%. Process CPU: −0.48% / +0.00% / −0.09%. Menger wall was +2.12% then −3.97% by block, so neither a cold speedup nor a cold regression is established. Host load snapshots 13% before, 32% after.

## Checks

- Direct traversal event comparison across all 241,102 captured queries and directed edge cases. Exact branch IDs/ranges, bound bits, axis-distance bits, leaf ranges, distance cutoffs, and accept/prune decisions. Ordered neighbor IDs and returned distance bits exact in trace and clean replay.
- Candidate `test-deps-score build-bench`: 16/16 build steps. All three cold fixtures match frozen ordered hulls, fit and probes in both blocks.
- Evidence: `build/bench/kd-sibling-frames/{sibling-frames.patch,stage-trace.py,trace.tsv,timing-summary.tsv,replay.tsv,replay-repeat.tsv,clean-cold/summary.json,score-and-build.log}`. Patch applies to `1e29077`. No production change.

## Recommendation

Worth keeping for simpler traversal state and a repeatable query-only win, not for a proven whole-solve win. If adopted, replace `KdSearchFrame` in place instead of shipping the two replay layouts. Keep the same shared storage owner and frame stride.
