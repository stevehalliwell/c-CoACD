---
"id": "01a27d5b-0f0f-7b0b-b522-6ffddc5b57c0"
"name": "add-cdt-arena-edge-tables"
"created_at": "2026-12-16T05:37:29.359Z"
"desc": "Use arena edge lookup for fixed constraints and cavity neighbors in the isolated CDT port."
"tags": []
"status": "review"
"priority": 0
---
## Outcome

Replace the per-cap fixed-edge set and per-cavity outer-neighbor map with caller-arena tables in the isolated CDT port. Production still uses pinned CDT.

## Technical contract

- Use canonical undirected edge keys. Preserve first insertion, duplicate detection, value replacement, split-edge deletion, and hanging-edge handling. No algorithm traverses these tables by bucket order on the cap path.
- Keep entries in checked power-of-two open-addressed C99 tables. Reuse the outer table across cavities. Scratch exhaustion publishes neither output rows nor usage. No fallback for either table.
- Preserve predicate, insertion, traversal, and ordered triangle results. Keep overlap/original-edge metadata, locator internals, and task stacks unchanged. The cap-only overlay does not finalize triangulations.

## Acceptance

- Stress insert, find, delete, clear, wrap, growth, and exhaustion against a direct C oracle. Compare ordered triples and statuses on crossing/duplicate constraints, recorded Windows and Linux caps, and short/retry cases. Record used scratch, not process memory.

## Checks

- Strict C99 table test matched 40,000 differential mutations on Windows and Linux. Checked zero key, epoch wrap, checked growth, and exhaustion while preserving existing entries.
- 15,694 Windows and 1,557 Linux real cap replays exact. 69 synthetic cases on Windows Debug/ReleaseFast and Linux ReleaseFast. Short-span, alignment, retry, and guard checks passed. Default Windows test 37/37.
- Largest observed topology/table span: 167,352 B on Windows; 160,984 B on the Linux frame. Reserving for submitted edge count reduced the Windows peak from 232,760 B versus growing both tables from empty. Both layouts keep old arena slices until the cap returns. Flip span measured separately. No timing or process-memory claim. Evidence: `build/bench/cdt-arena/edge-tables/`.
