---
"id": "01a27e4d-23e4-7dcd-b9a3-178de2d9c9c9"
"name": "port-cdt-triangle-writes-to-c99"
"created_at": "2026-12-16T10:01:54.404Z"
"desc": "Port fixed-row flip and vertex insertion mutations to strict C99, preserving triangle IDs, links, and flip-stack order."
"tags": []
"status": "review"
"priority": 0
---
## Outcome

C99 writes triangles during flips, interior insertion, and insertion on a shared edge. The staged C++ layer supplies allocated rows and handles status.

## Technical contract

- Borrow existing triangle and adjacent-triangle spans. No new allocations. Preserve assigned row IDs, winding, first-match neighbor rewrite, adjacency, and flip-stack push sequence. Preserve shortage checks before topology writes and on stack pushes.

## Acceptance

- Strict C99 fixed-row tests cover the three edits, all slots, absent neighbors, and stack shortages. Windows/Linux captured and synthetic output exact; cold frozen cases and probes exact. Compare scratch peaks, optimized code and warmed batches against `feb7aa6`.

## Checks

- 300 fixed-row cases passed. 17,251 captured caps and 71 synthetics per platform exact, with unchanged scratch/flip peaks. Windows ReleaseFast build/test 58/58; sixteen cold processes pass frozen hull and probe gates. No repeatable warm gain or established cold change. [Details](../../bench/cdt-c99-surface.md#c99-triangle-writes).
