---
"id": "01a280c7-f734-76a1-a05e-f6a5ffb0b2f1"
"name": "port-cdt-vertex-insertion-to-c99"
"created_at": "2026-12-16T21:35:18.324Z"
"desc": "Port the bulk vertex driver and fixed-edge repair to C99 and remove their staging rewrites."
"tags": []
"status": "review"
"priority": 0
---
## Technical contract

- Use C99 functions for the FIFO bulk schedule, initial vertex walk/split/flip, and split at a known fixed crossing. Preserve walk starts, slot claims, ordered triangle writes, LIFO flips, and decline versus shortage. Initial flips skip the fixed table. Repair keeps it live through flips, then erases the crossed edge and inserts the two halves in order.
- Preserve scheduler allocation order and guarded rewind, and publish split ID only after repair succeeds. Keep the staged constraint loop, caller retries and production CDT unchanged. Remove staging rewrites once no live caller needs them.

## Acceptance

- Strict-C99 cases for both insertion paths, declined walks, fixed repair and shortage, and scheduler rewind with and without growth. Exact captured and synthetic cap replay on Windows/Linux, unchanged scratch peaks, and frozen Windows hulls and probes. Compare code and warm/cold latency to `a3491a7`.

## Checks

- Eight direct cases pass. All 17,251 captured caps and 71 synthetics per platform exact, with unchanged scratch peaks. Windows ReleaseFast 75/75; sixteen fresh cold processes match frozen hulls and probes.
- Generated headers −211 lines; kernel code −55 B and benchmark executable −512 B. Contended warm batches favor the port, cold blocks disagree on wall direction. No clean latency claim. [Measurements](../../bench/cdt-c99-surface.md#c99-vertex-insertion-and-fixed-edge-repair).
