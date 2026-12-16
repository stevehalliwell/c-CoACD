---
"id": "01a27d55-7ff8-79ec-b8eb-14a58812c96b"
"name": "add-cdt-cap-topology-arena"
"created_at": "2026-12-16T05:31:25.048Z"
"desc": "Move CDT cap topology and cavity index storage to a checked caller arena in the replay backend."
"tags": []
"status": "review"
"priority": 0
---
## Outcome

Move cap vertices, triangle rows, vertex-to-triangle indices, and the three cavity index lists into caller scratch in the [CDT comparison](compare-cdt-flip-arena-with-vendor.md). Keep production pinned.

## Technical contract

- Allocate aligned slices from a fixed span. Reuse cavity lists across edge iterations. Growth within the span preserves indices and row order; old slices remain valid until the cap returns. Exhaustion returns `DEPS_OUT_OF_MEMORY` without emitting rows or usage. No fallback for converted storage.
- Keep the existing flip span and ordered raw cap output. Preserve locator traversal, robust predicates, constraint splitting, and `5e-17`. Leave locator internals, the BFS queue, and constraint/cavity maps on the vendor path.

## Acceptance

- Replay all captured caps against the pinned oracle. Exercise exact and short arena spans, guard bytes, retry, bad alignment, and intersecting constraints that grow topology. Compare same-platform results. Report used bytes separately from reserved scratch; do not infer a process-memory or latency gain.

## Checks

- Windows: 15,694 real caps matched; Linux: 1,557 same-platform frame caps matched. 69 synthetic cases passed on Windows Debug/ReleaseFast and Linux ReleaseFast. Real captures peaked at 101,812 used arena bytes and 65 flip IDs on Windows; Linux frame peaked at 95,444 B and 64 IDs. These are used bytes, not process memory or a universal bound.
- Exact-size and one-short spans, untouched guards, retry, bad alignment, and a strict C99 arena smoke passed. Replay reserves 4 MiB and 4,096 flip IDs plus guards. The arena includes old slices left behind by growth. Evidence: `build/bench/cdt-arena/topology/`.
