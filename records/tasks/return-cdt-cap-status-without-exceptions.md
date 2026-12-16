---
"id": "01a27d72-658f-7910-acaf-e1d1d5d8e2af"
"name": "return-cdt-cap-status-without-exceptions"
"created_at": "2026-12-16T06:02:58.831Z"
"desc": "Return explicit cap decline and bounded-storage statuses in the CDT arena replay candidate."
"tags": []
"status": "review"
"priority": 0
---
## Outcome

Return explicit status for decline, scratch shortage, and fixed output shortage in the isolated cap replay candidate. Keep production CDT unchanged.

## Technical contract

- Preserve geometry, visit order, input/inserted IDs, and ordered output. A vendor-style geometry decline returns `DEPS_NO_RESULT`; scratch or output shortage returns `DEPS_OUT_OF_MEMORY`. Failures do not publish rows, output size, or usage.
- Build only the one-shot raw-cap kernel. Keep caller-owned fixed scratch/output and no allocation fallback. Bound input and index conversions before work. No C99 geometry port or production adoption in this slice.

## Acceptance

- Same-platform captures and synthetics match pinned CDT. Exercise duplicate decline, arena and flip shortage, short output, exact retry, and guards. Compile candidate with exceptions disabled and check for exception or allocation references. Benchmark timings separately.

## Checks

- Windows 15,694 and Linux 1,557 real caps exact. 70 synthetics on Windows ReleaseFast/Debug and Linux ReleaseFast. Includes zero and intermediate scratch cuts, short output with no growth callback, retry, and invalid input checks. Direct locator: 1,762 nearest IDs exact on Windows.
- Candidate compiled with `-fno-exceptions -Werror=unused-result`. Optimized Windows IR had no allocator or exception-runtime references after making one-shot BFS insertion explicit. Replay observed no ordinary C++ allocations in arena calls, including failed tested calls. Programming-invariant aborts remain; ordinary decline and shortage do not abort.
- Evidence: `build/bench/cdt-arena/explicit-status/`.
