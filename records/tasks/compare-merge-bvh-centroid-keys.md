---
"id": "01a28649-a5e2-7625-b220-c0e497325060"
"name": "compare-merge-bvh-centroid-keys"
"created_at": "2026-12-17T23:15:03.266Z"
"desc": "Test cached AABB midpoint keys in merge BVH median selection. Preserve tree and score bits; measure the trade of fewer midpoint calculations for larger rows."
"tags": []
"status": "done"
"priority": 0
"depends_on": ["tasks/profile-triangle-bvh-build-stages"]
---
## Outcome

Cache three AABB midpoint keys per triangle in the median builder. Keep the exact tree and score; accept the larger scratch layout for the measured build-cycle reduction.

## Technical contract

- Baseline `6d5ac85`. Precompute `0.5 * lo + 0.5 * hi` for each axis during row preparation. Compare the cached key and original triangle ID in the same `nth_element` call. Preserve row and node order, bound bits, scoring, and public interfaces.
- Measure the larger triangle row in the existing caller-owned scratch layout. Keep the same reserve, shortage and rewind policy. Do not retain another index or change sampling or queries.

## Acceptance

- Compare every built tree's ordered triangles, range fields, and bounds bits against the unchanged builder in a shadow build. Verify exact adopted outputs, fit, probes, and Box3D on all ten fixtures. Run focused scratch, score, and build checks.
- Compare triangle row bytes, midpoint counts, and matched per-thread CPU cost of complete builds. User approved adoption from exactness and repeatable lower build cycles without waiting for a clean solve. Do not infer a full-solve speedup from these measurements.

## Checks

- Two Windows shadow passes compared order, range fields and bound bits on 9,412 trees. Both shadow passes and the uninstrumented candidate matched all ten adopted exports, fit, probes and native Box3D. ReleaseFast focused build/tests 16/16; Debug 84/84, including 15,537 distance checks, 78 pairs and exact/short scratch tests.
- `TriangleRow` grew from 56 to 80 B. Menger largest scratch layout grew from 5,765,104 to 7,337,008 B (+1,571,904 B, +27.3%). Menger midpoint evaluations fall from 366,846,636 to 17,784,576 (−95.2%, calculated from matched comparator/input counts).
- Paired in-process shadow builder cycles fell on all ten fixtures both runs and in both build orders. Total build cycles down 2.3–5.8% across the runs: teapot −4.31%/−5.30%, frame −5.80%/−4.50%, Menger −2.76%/−2.33%. These cycles exclude allocations and query work. The shadow layout and cache state differ from production; wall results were contended. No solve speed claim.
- Promoted the tested source unchanged. Production ReleaseFast 102/102; all ten production outputs, fit, probes and Box3D remained exact. Windows 14 export names and ordinals, installed headers and notices unchanged.
- Clean full-solve timing remains unverified. CPU was still at 91.9–99.1% near the shadow runs. Query traversal uses the larger row stride too.
- Evidence: `build/bench/triangle-bvh-centroid/`, especially `comparison.json`, `cached-midpoints.patch`, and `production-parity/summary.json`.
