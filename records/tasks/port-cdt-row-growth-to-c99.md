---
"id": "01a280bb-8056-79bd-b753-02c48dbc88e2"
"name": "port-cdt-row-growth-to-c99"
"created_at": "2026-12-16T21:21:41.462Z"
"desc": "Replace remaining staged C++ row growth with C99 spans and remove retired geometry utility types."
"tags": []
"status": "review"
"priority": 0
---
## Technical contract

- Use plain C99 spans for point, adjacency, triangle and pending-constraint rows. Retain reserve and doubling order, alignment, copies of live rows, ID limits, LIFO order, and shortage propagation. No heap fallback. Prepared topology uses `cdt_triangle_row`; remove staged utility headers once their types are unused.
- When two triangle slots fit, claim both without initializing placeholder rows. The next split overwrites them before any read. Keep ordered slow-path growth and partial scratch on failure. No change to observed caps, failure contracts, or production backend.

## Acceptance

- Strict-C99 checks for alignment, preserved rows and arena use, short spans, triangle pair boundaries and point/adjacency growth order. Exact Windows/Linux capture and synthetic replay, unchanged scratch peaks, and frozen cold hulls/probes. Compare optimized code, executable and warm/cold latency to `495dac3`.

## Checks

- Eight direct cases pass. All 17,251 captured caps and 71 synthetics per platform exact; arena and flip peaks unchanged. Windows ReleaseFast 73/73; sixteen fresh cold processes match frozen hulls and probes.
- Staged headers −235 lines, optimized kernel −1,512 B, and benchmark executable −1,536 B. Warm batches favored the port on a contended host; cold mixed. No clean latency claim. [Measurements](../../bench/cdt-c99-surface.md#c99-arena-row-growth).
