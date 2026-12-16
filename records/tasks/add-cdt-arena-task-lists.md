---
"id": "01a27d60-0873-7bdd-8c85-fb6d3a0354c0"
"name": "add-cdt-arena-task-lists"
"created_at": "2026-12-16T05:42:55.347Z"
"desc": "Borrow caller storage for CDT insertion queues and constraint task lists in the replay backend."
"tags": []
"status": "review"
"priority": 0
---
## Outcome

Move bulk vertex insertion indices, the BFS queue, and both constraint task lists into caller scratch in the isolated CDT port.

## Technical contract

- Keep the vendor median partition, axis/tie choices, and FIFO child order. Use a fixed-capacity ring and a plain task row. Rewind the bulk-insertion scratch after its last use if no later arena allocations have extended that phase. Report high-water bytes across phases, not just the final cursor.
- Keep edge follow-up and pseudo-polygon task LIFO order. Reuse list storage across constraints. Insufficient scratch returns `DEPS_OUT_OF_MEMORY` without cap rows or usage. No production switch, predicate changes, or new geometry decisions.

## Acceptance

- Replay Windows and Linux captures and synthetic constraints. Check queue wrap, high-water bytes, exact/short spans, and retry. Pin the existing ordered triangle results; no latency claim.

## Checks

- 15,694 Windows and 1,557 Linux real cap replays exact. 69 synthetic cases passed on Windows Debug/ReleaseFast and Linux ReleaseFast. Exact and one-short spans, recovery, and guards passed.
- Strict C99 ring test exercised 1,024 wrap cycles, full/empty failure, and high-water preservation across rewind. Edge-table regression still passes. Windows used arena peaked at 167,360 B; Linux frame at 160,992 B. Evidence: `build/bench/cdt-arena/task-lists/`.
