---
"id": "01a28658-071c-73ae-b59c-1c02e4019b66"
"name": "compare-merge-bvh-id-partition"
"created_at": "2026-12-17T23:30:45.660Z"
"desc": "Partition triangle IDs while keeping AABB and midpoint rows stationary. Compare exact trees and phase work against the midpoint-cache production builder."
"tags": []
"status": "done"
"priority": 0
"depends_on": ["tasks/compare-merge-bvh-centroid-keys"]
---
## Outcome

Find whether swapping IDs instead of full rows makes merge BVH construction and queries cheaper.

## Technical contract

- Baseline `e0206da`. Keep stationary bounds and midpoint rows indexed by original triangle ID. Partition a `size_t` ID array with unchanged axis, tie, and median rules. Query the compact IDs directly in the same leaf order.
- Keep the same peak scratch requirement. Rewind stationary build rows before query; keep ordered IDs, nodes, and query frames until the directed pass ends. Preserve shortage, score, merge policy, and installed interfaces.

## Acceptance

- Compare every tree's triangle order, node ranges, and bounds bits to the full-row builder. Compare directed score bits and exact outputs, fit, probes, and Box3D across the ten fixtures. Check exact capacity, shortage, and rewind.
- Pair baseline and candidate build and query cycles separately, with both orders. Use clean whole-solve blocks if available and diagnostic evidence favors the candidate. Do not claim a solve gain from phase counters. Keep the experiment isolated until review.

## Checks

- Two shadow runs matched 9,412 ordered trees, including every triangle ID, node range, bound and midpoint bit. Directed score bits matched across passes covering 30,109,324 queries. Both shadow runs and the uninstrumented candidate matched all ten adopted OBJ exports, fit, probes and Box3D. ReleaseFast 89/89 for both builds, including 15,537 independent distance checks, 78 varied pairs, and exact/short/reused scratch.
- Candidate partitions 8-byte IDs instead of 80-byte rows. Peak scratch identical. Menger's largest tree rewinds 4,715,712 B of build-only rows before query; arena backing stays reserved.
- Build cycles regressed in all 40 fixture/run/order groups. Teapot +3.09%/+4.23%, frame +23.08%/+30.91%, Menger +2.09%/+4.16%. Query deltas on the same fixtures: −0.82%/−1.81%, −0.53%/+2.87%, +0.01%/+0.70%. The compact query IDs did not reliably offset the build loss. Extra indexed reads are a plausible cause; not isolated. Host contended; phase cycles are not clean solve timings.
- Reject the candidate. No clean solve comparison warranted; no production changes. Prefer a quiet-host baseline of the two adopted optimizations before another layout change.
- Evidence: `build/bench/triangle-bvh-id-partition/{comparison.json,partition-ids.patch,stage-shadow.py,candidate-parity/summary.json,shadow-parity/summary.json,shadow-reverse-parity/summary.json}`.
