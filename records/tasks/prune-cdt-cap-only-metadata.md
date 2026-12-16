---
"id": "01a27d6b-76fb-7bef-aa14-4a7ed9355a5e"
"name": "prune-cdt-cap-only-metadata"
"created_at": "2026-12-16T05:55:24.539Z"
"desc": "Omit unused constraint metadata from raw cap replay and count allocations on successful arena calls."
"tags": []
"status": "review"
"priority": 0
---
## Outcome

Remove overlap counts and original-edge lists from the isolated `TryResolve` cap path. Check successful calls with preallocated output for C++ allocation requests.

## Technical contract

- Raw cap output scans ordered triangles and never classifies boundary layers or conforms constraints. Neither metadata table feeds a geometry decision in `TryResolve`. Retain fixed-edge membership, all split and queue operations, and all predicates. Do not generalize the overlay to other CDT APIs.
- Count allocation requests only within the candidate call with no output growth; separate success from declines and scratch retry. C++ exception handling is not a no-allocation contract. No production switch or cold latency claim.

## Acceptance

- Same-platform direct and captured replay exact. No observed `operator new` calls on successful candidate caps with bounded output. Use a vendor allocation positive control. Short spans still report `DEPS_OUT_OF_MEMORY` with untouched output.

## Checks

- 15,694 Windows and 1,557 Linux real caps replayed exactly. 70 synthetic cases passed on Windows Debug/ReleaseFast and Linux ReleaseFast, including two declines and 66 with inserted vertices. Short-span guards and retries passed. Default Windows tests: 37/37.
- Successful candidate calls requested zero ordinary C++ `new` or `new[]`, including exact-size retries. Successful pinned-oracle calls requested 9,970,144 on the Windows captures and 1,424,675 on the Linux frame. Replay preallocated output. Counts exclude C and exception-runtime allocations and do not measure memory peaks or timing.
- Still a C++ storage overlay. Decline and exhaustion paths still unwind C++ exceptions. Evidence: `build/bench/cdt-arena/cap-only/`.
