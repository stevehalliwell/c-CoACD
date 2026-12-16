---
"id": "01a27dc2-785e-71b6-b1c5-88480589075f"
"name": "port-cdt-bulk-schedule-to-c99"
"created_at": "2026-12-16T07:30:26.526Z"
"desc": "Port the one-shot cap BFS queue to C99, compact its tasks, and remove floating-point queue sizing."
"tags": []
"status": "review"
"priority": 0
---
## Outcome

C99 drives the cap's one-shot vertex insertion schedule. Remove the overlay's C++ queue template and floating-point sizing. Production and geometry routines stay unchanged.

## Technical contract

- Fixed caller spans for IDs and queue tasks. Replace per-task pointer pairs with unsigned offsets. Preserve bounding-box arithmetic, ID permutation, root parent, and left-then-right FIFO order.
- Queue capacity uses the same integer count as pinned CDT. The C++ adapter handles arena allocation, insertion failure, and the existing phase rewind.

## Acceptance

- Strict C99 compile. Full `(vertex, parent)` traces match the pinned algorithm across ties, anisotropic and duplicate distributions, and sizes around powers of two. Check capacity, short spans and guards.
- Windows and Linux ordered replay matches pinned cap output. Check frozen Windows cold outputs and existing probes. Compare warmed cap batches to `ded56b8`; distinguish scratch and object size from measured latency.

## Checks

- 908,292 insertion pairs across 2,112 traces, 15,694 Windows and 1,557 Linux real cap replays, and 71 synthetic cases per platform matched. Four frozen cold fixture hull reports and eight probes passed. Windows build/test 49/49, including arena adapter; strict C99 scheduler tests passed on Windows and Linux.
- Queue slots 56 → 48 B, total peak arena use unchanged. Optimized Windows COFF code 43,007 → 42,218 B. No repeatable warmed cap speedup. Isolation and phase results: [C99 cap surface audit](../../bench/cdt-c99-surface.md#c99-bulk-insertion-scheduler-checks).
