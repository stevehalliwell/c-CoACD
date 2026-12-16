---
"id": "01a27c25-993a-73d9-bfb5-ce998529a41d"
"name": "compare-pruned-bullet-and-local-arena-hull"
"created_at": "2026-12-15T23:59:28.570Z"
"desc": ""
"tags": []
"status": "review"
"priority": 0
---
## Outcome

Compare two arena-backed hull kernels without changing the default solver. Determine whether removing Bullet's supporting types and intermediate output arrays preserves order at comparable cost.

## Technical contract

- Use the current unshrunk Bullet adapter at `99a8f79` as oracle. Inputs borrow XYZ rows; outputs append ordered vertices and local triangle indices without altering the prefix.
- Pruned candidate keeps Bullet's vector layer and hull math. Local candidate uses plain hull state, free functions, and three float lanes in place of `btVector3`. Both retain the original algorithm and attribution, not independent hull algorithms.
- Borrow fixed aligned scratch and output storage for one call, return `DEPS_OUT_OF_MEMORY` without output changes on exhaustion, and retain no borrowed pointers. No implicit heap fallback in the candidates.

## Acceptance

- Compare exact coordinate bits, vertex order, triangle indices and winding on isolated fixtures and a staged live solver replay. Test scratch and output exhaustion plus recovery. Do not switch production.
- Measure isolated repeated adapter timings, Bullet allocation requests, candidate used arena span, source lines, and compiled object code. Keep solve exactness checks untimed for conclusions about speed.

## Checks

- Both candidates match all 12 isolated cases and all 1,630 live Bullet calls across seven solver fixtures. Seven cold outputs also match frozen ordered bytes. Peak used candidate scratch in live replay: 5,282,432 B each.
- Local layout initially fused the reconstruction multiply/add and changed tetrahedron XYZ bits. Explicitly separate both float operations. Staged default ReleaseFast differential passes.
- Both candidates pass scratch exhaustion, short output, exact-size recovery, and the strict C99 header compile. Local source is 1,254 lines vs 1,780 pruned and 2,554 baseline. Local and pruned compiled code differ by 112 B; isolated timings do not show a consistent winner between candidates.
- Production unchanged. Forced QuickHull fallback, production workspace ownership and growth, non-Windows validation, and clean whole-solver timing remain open adoption checks.
- Report and source snapshots: `build/bench/bullet-spike/`. Static and network-blocked Chromium checks passed. Shared harness: `bench/probes/bullet_spike.cpp`.
