---
"id": "01a28608-5198-7dea-bd35-0e1800b4470d"
"name": "test-triangle-bvh-last-hit"
"created_at": "2026-12-17T22:03:41.848Z"
"desc": "Test the last successful triangle as an early-exit witness in one directed merge BVH pass. Verify exact scores and clean solve performance."
"tags": []
"status": "done"
"priority": 0
"depends_on": ["tasks/profile-triangle-bvh-and-drop-merge-face-ids"]
---
## Outcome

Find whether testing the previous accepted triangle before BVH traversal saves time without changing any score.

## Technical contract

- Keep one original triangle ID per directed score. Set it only when the walk finds a triangle at or below the inherited squared maximum. Reset for each target tree. Use the same distance kernel and comparison before the next walk.
- If the hint misses, traverse the same tree with the same bound and no hint-derived cutoff. Do not change build, sampling, distance arithmetic, merge policy, scratch layout, or interfaces.
- Stage the candidate under ignored `build/`. Separate counted exactness from clean timing.

## Acceptance

- In diagnostic builds, replay the unchanged walk for every accepted shortcut. Compare result bits and record attempts, hits, saved triangle tests and node pops per direction. Compare exact hull exports and quality to the adopted BVH.
- Original gate: two opposing clean timing blocks vs `62e5ef9` (same scorer as `c9fad78`), at least 2% lower Menger CPU in both blocks and no consistent wall or small-fixture regression. Clean run did not finish. User approved adoption based on bit-exact scores, exact outputs and fewer checks without a verified speedup.
- If promoted, check bounded reuse, focused exhaustive scores, ten adopted fixture exports/fit/Box3D, and Windows build/tests and exports before review.

## Checks

- Both staged Windows builds match all ten adopted OBJ exports, hull hashes, fit, probes, and native Box3D output. Diagnostic walk replay checks each accepted hint: 11,249,124 bit-exact shortcuts across 15,054,662 queries. No score mismatch. Snapshot ReleaseFast 89/89 steps; exhaustive 15,537 comparisons and 78 pairs, directed hint hit/miss/reset cases, and focused UBSan pass.
- Teapot / frame / Menger skipped 74.57% / 43.72% / 84.18% of queries. Net triangle-test reductions 48.77% / 17.43% / 65.95%, including every failed hint. Menger node pops down 81.29%. Full diagnostic walk counts agree with checkpoint profile on all three fixtures. Counts are not speed measurements.
- Clean timing attempt timed out during the second Menger block; no complete comparison summary. Host at 92–99.6% CPU during follow-up checks, dominated by an unrelated workload. No solve speed claim.
- Promoted the exact candidate source and directed regression test. Production ReleaseFast 102/102 and Debug 84/84; all ten production OBJ exports, fit, probes and native results match the approved scorer. Windows 14 export names and ordinals, installed headers and notices unchanged.
- Evidence under `build/bench/triangle-bvh-witness/`: `last-hit.patch`, `hint-counts.json`, `production-parity/summary.json`, candidate and count parity, `ubsan.log`, `clean-cold/` (incomplete), and `host-preflight.log`.
