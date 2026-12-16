---
"id": "01a280b1-89a9-7709-878e-9dfdbe1b504a"
"name": "port-cdt-initial-rows-to-c99"
"created_at": "2026-12-16T21:10:48.489Z"
"desc": "Size and initialize pre-reserved topology rows for the one-shot CDT cap directly in C99."
"tags": []
"status": "review"
"priority": 0
---
## Technical contract

- Compute the same initial capacities, including the existing 1.1× rule from 1,000 points. Reserve triangle, vertex and adjacency spans in the same order. Only after all reserves succeed, write the three seed points and triangle, copy the borrowed XY span, and initialize attached triangle IDs. Publish the same row counts before FIFO bulk insertion. Leave split-vertex growth and production CDT unchanged.
- Span writes are fixed-size and do not call an allocator. Preserve output transaction, triangle/vertex order, and reserved bytes. Keep point and triangle layout checks at the C++ seam.

## Acceptance

- Strict-C99 checks for exact seed/XY/adjacency rows, unused-slot guards and capacity boundaries. Exact Windows/Linux replays and unchanged arena and flip peaks; frozen Windows cold hulls and probes. Compare optimized code and warm/cold latency to `598de5e`.

## Checks

- Six seed span checks and 65,662 capacity checks pass. All 17,251 captured caps and 71 synthetics per platform exact. Arena and flip peaks unchanged. Windows ReleaseFast 71/71; sixteen cold processes match frozen hulls and probes.
- Staged headers −54 lines; optimized kernel −358 B; benchmark executable −512 B. Timings inconclusive under host contention. [Measurements](../../bench/cdt-c99-surface.md#c99-initial-rows).
