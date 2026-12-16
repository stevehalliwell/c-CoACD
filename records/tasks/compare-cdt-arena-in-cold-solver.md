---
"id": "01a27d85-31b4-7f23-843f-1dcb03d2de65"
"name": "compare-cdt-arena-in-cold-solver"
"created_at": "2026-12-16T06:23:30.740Z"
"desc": "Link an arena CDT override into a benchmark-only solver and compare exact output, collision probes, and cold resources."
"tags": []
"status": "review"
"priority": 0
---
## Outcome

Compare the full serial solver with one benchmark-only substitution: fixed-arena CDT for pinned CDT. Do not change the default solver or public headers.

## Technical contract

- Stage the pinned overlay. Link the arena adapter only into `coacd-bench-cdt-arena`. Retain a lazy 256 KiB topology slab per thread, borrow a small flip span, and retry capacity shortages in temporary backing. No vendor fallback. Keep projection, one-based triples, clipping filters, and stitching unchanged.
- Prepare builds topology once and publishes exact row count. Grow caller output once outside the kernel. Emit from unchanged scratch; short or invalid output does not consume prepared state. Success consumes it.
- Compare exact ordered hull hashes, counts, and collision probes before interpreting timings. Use matched ReleaseFast serial builds, fresh processes, and alternating ABBA/BAAB. Report wall solve time separately from whole-process CPU and peak memory. Measure allocation requests only in separately instrumented runs.

## Acceptance

- Replay ordered statuses/triples and test prepare reuse, output shortage, and scratch retry. Verify candidate links the arena adapter without pulling the vendor adapter. Default tests still pass. Compare cold public controls/repaired meshes and qualified private derivatives against pinned; retain private evidence under ignored `build/`. No production adoption in this task.

## Checks

- Candidate archive omits the vendor adapter; Windows PDB contains arena kernel/adapter and no `deps_cdt.obj`. Pinned PDB contains `deps_cdt.obj`. Windows default tests 37/37 steps passed. Adapter test covers 256 KiB shortage, growth, preserved prefix, short/repeated emit, and reentry from output growth. Ordered Windows cap replay: 15,694 real and 70 synthetic cases exact.
- Windows: six full fixtures matched frozen ordered hull and quality rows, 12 probes passed. All 32 clean cold processes across five meshes matched frozen output. Linux Docker: five cold fixtures matched the same-platform pinned solver, including eight passing probes. These fixtures do not establish general collision equivalence.
- Windows Ryzen 5 7600, Zig 0.17.0 ReleaseFast, two four-process blocks per public workload. Teapot wall median −6.5% (pinned 3.628–3.941 s; arena 3.447–3.619 s). Menger −5.3% (37.172–39.288 s vs 35.140–37.842 s). Voron frame −10.2% overall, but block deltas were −2.1% and −11.0%. Voron and Menger ranges overlap. Median process CPU −8.8%, −3.4%, and −2.1%, respectively. Public peak working-set deltas −3.2%, −1.4%, +0.4%; private commit deltas −1.3%, −0.8%, −0.1%. No broad memory gain.
- Separate counted runs, exact output: Menger 14,318,195 → 284,425 ordinary C++ requests and 22,059,183,268 → 2,846,876,472 B cumulative payload. Frame and teapot requests fell 98.2% and 96.0%; cumulative payload fell 80.6% and 89.7%. Counts exclude C allocation and are not memory peaks. No timing from these runs.
- Windows benchmark executable 1,638,400 → 1,613,312 B; unstripped Linux benchmark executable 10,833,256 → 11,261,928 B. This is not shipped library size. Evidence: `build/bench/cdt-arena/solver/`.
