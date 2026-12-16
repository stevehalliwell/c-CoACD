---
"id": "01a27e30-7b05-7bb4-bca5-d83d20099299"
"name": "specialize-cdt-cap-topology"
"created_at": "2026-12-16T09:30:36.165Z"
"desc": "Remove dormant CDT APIs from the staged cap and test mutation-only neighbor loads on accepted flips."
"tags": []
"status": "review"
"priority": 0
---
## Outcome

Stage only the CDT topology needed for one cap. Remove dormant finalization, conformance, locator, and alternate insertion code. Test deferring mutation-only flip adjacency reads. Production stays pinned.

## Technical contract

- Keep raw triangle order, super-triangle rules, `TryResolve`, `5e-17` tolerance, triangle/vertex IDs, predicate arithmetic, and scratch/output contracts. One vertex batch precedes constraints. Keep SplitMix walk order; remove only the unused bulk shuffle.
- Test C99 slot lookup with mutation-only neighbor reads deferred. Keep it only if clean batches support it. Split initial flips from constraint repair so only repair probes the fixed-edge table.

## Acceptance

- Count staged source lines and optimized code separately. Exact Windows and Linux cap replay, including crossing repair, shortages, and retries. Frozen Windows cold hulls and probes pass. Compare clean warmed batches against `11b23c0` and against pruning alone; state timing limits.

## Checks

- Staged CDT header lines 3,393 → 1,996; optimized Windows kernel code 31,820 → 32,218 B. C99 late neighbor loads regressed two batches versus pruning alone and were removed. Initial flips now skip fixed-edge lookup; constraint repair still checks.
- Exact status and rows for 17,251 captured caps plus 71 synthetic cases per platform. Windows Debug replay covered synthetics and the public frame; Windows ReleaseFast build/test 52/52. Four frozen hulls and eight probes passed.
- Warmed cap medians −3.0% to −5.6% vs `11b23c0` in two runs. Same arena/flip peaks. Sixteen clean cold processes stayed exact; no cold wall-time gain established. [Details](../../bench/cdt-c99-surface.md#cap-only-topology-and-flip-phases).
