---
"id": "01a27d3e-99c4-788f-b374-9dc9330eb211"
"name": "compare-cdt-flip-arena-with-vendor"
"created_at": "2026-12-16T05:06:24.324Z"
"desc": "Capture real cap triangulations and compare a fixed-capacity C-style flip stack against pinned CDT."
"tags": []
"status": "done"
"priority": 0
---
## Outcome

Start the CDT arena port with real cap replay and one isolated storage change: replace the heap-backed per-vertex flip stack with a borrowed C99 span. Keep pinned CDT in production.

## Technical contract

- Replay projected XY and directed, one-based constraints in submission order. Check status and exact ordered triples before clip filters or stitches them. Preserve `TryResolve`, `5e-17`, predicates, tie order, triangle slot order, and inserted-vertex IDs.
- The candidate reuses a caller-owned `unsigned[]` and a plain `{items, capacity, size, peak}` cursor for all vertex and intersection insertions in one cap. Reset the cursor between inserts. A full span returns `DEPS_OUT_OF_MEMORY`, not a triangulation decline; do not publish cap rows on scratch exhaustion. Other CDT containers and allocation remain unchanged in this slice.
- Stage only the candidate header overlay from the pinned vendor; never modify the submodule. Keep vendor notices. Capture only in a diagnostic build; geometry and reports stay in ignored `build/` paths.

## Acceptance

- Replay known real inputs plus crossing, duplicate, near-coincident and declined cases through the unchanged oracle and candidate. Check exact and one-short spans, output prefix preservation, and reuse after failure.
- Record flip-depth high-water separately from supplied capacity. Do not use capture runs to claim speedups. Keep final production replacement, CDT storage beyond the flip stack, and SI out of this slice.

## Checks

- Windows ReleaseFast: 15,694 real caps from three workloads matched the captured status and all ordered triples, both with the pinned oracle and with the candidate. All three frozen final hull outputs matched. Linux x86-64 ReleaseFast: 1,557 same-platform frame caps matched.
- Windows peak: 65 flip IDs (260 B); Linux frame peak: 64 IDs (256 B). Replay supplies 4,096 IDs to discover peaks, then checks exact and one-short spans at each new high-water mark. No publication or guard writes on short spans. 69 synthetic cases on both platforms, including crossing, repeat, near-coincident, and duplicate-vertex decline. Strict C99 stack smoke, malformed capture rejection, and Windows default test/install 47/47 passed.
- An exploratory larger random constraint graph timed out inside unmodified Linux CDT, before the candidate ran. Kept it out of the default generated cases. No change to CDT's constraint failure behavior.
- Evidence under ignored `build/bench/cdt-arena/`. Next port slice: caller-owned cap topology and cavity storage. Keep vertex insertion and constraint repair order under the same replay gate.
