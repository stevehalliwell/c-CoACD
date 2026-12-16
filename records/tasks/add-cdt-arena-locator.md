---
"id": "01a27d67-66a4-7a9c-bb3a-f5de960ba399"
"name": "add-cdt-arena-locator"
"created_at": "2026-12-16T05:50:58.212Z"
"desc": "Store CDT point locator nodes, leaf IDs, and nearest-query work in caller scratch without changing walk starts."
"tags": []
"status": "review"
"priority": 0
---
## Outcome

Borrow caller storage for locator nodes, leaf point IDs, and nearest-query stack in the cap replay backend. Production still uses pinned CDT.

## Technical contract

- Keep vendor node IDs, ordered leaf insertion, box extension, split arithmetic, subtree visit order, and strict nearest-distance comparison. Preserve nearest-point ties because the selected ID starts the triangle walk.
- Use bounded arena rows and inline leaf ID arrays. No locator-owned heap storage or fallback. Propagate scratch exhaustion without output or usage publication. Keep constraint metadata unchanged in this slice.

## Acceptance

- Same-platform exact captured and synthetic replay, including regular-grid ties and inserted intersection vertices. Compare nearest-point IDs directly on a mixed lattice and clustered fixture. Check short scratch, guards, and retry. No process-memory or latency claim.

## Checks

- 1,762 nearest-point IDs exact on each platform. The direct test covers equidistant queries, internal node splits, and root extension after initialization.
- 15,694 Windows and 1,557 Linux real cap replays exact. 70 synthetic cases passed on Windows Debug/ReleaseFast and Linux ReleaseFast, including a 121-point grid. Exact and one-short spans, recovery, and guards passed.
- Real captures peaked at 167,504 B of used arena on Windows and 161,136 B on Linux, plus separate flip IDs. The first bulk insertion uses explicit BFS parents as walk starts; the unchanged locator handles paths that ask for a nearest point. Evidence: `build/bench/cdt-arena/locator/`.
