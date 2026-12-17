---
"id": "01a285e5-7bef-730d-a7e6-040fa651285e"
"name": "profile-triangle-bvh-and-drop-merge-face-ids"
"created_at": "2026-12-17T21:25:38.927Z"
"desc": "Profile the shipped triangle merge scorer and stop writing unused merge sample face IDs. Preserve exact sample points, RNG, and hull output."
"tags": []
"status": "done"
"priority": 0
"depends_on": ["tasks/adopt-triangle-bvh-merge-score"]
---
## Outcome

Identify the next production BVH target. Test removing unused merge face IDs without changing scoring. Keep the cleanup only if clean timing does not show a repeat regression.

## Technical contract

- Profile `c9fad78` in isolated serial builds. Separate phase timing from traversal counters: size/reserve, sampling, build, query; node and leaf visits, triangle tests, and inherited-max exits. No diagnostic instrumentation in production.
- Merge keeps XYZ sample buffers only. Partition still records face IDs and uses KD. Move only XYZ capacity across the phase boundary. Preserve sample coordinates and order, RNG draws, volume term, merge policy, scratch lifetimes, and public interfaces. No BVH algorithm change.

## Acceptance

- Separate timings and counts on teapot, Voron frame, and Menger. Diagnostic outputs match frozen production. No end-to-end timing claim from instrumentation.
- Directly check exact XYZ and RNG with and without face IDs, including zero resolution. Verify exact adopted outputs, fit, and native Box3D on the ten spike fixtures; existing score and cache checks pass.
- Clean interleaved cold blocks vs `c9fad78` after exactness. Treat small or inconsistent deltas as inconclusive.

## Results

- Separate timing and count builds: 6/6 solves match the checkpoint's OBJs, fit, and Box3D gates. Instrumented phase totals (build / query): teapot 52.76 / 164.68 ms, frame 25.36 / 13.92 ms, Menger 871.47 / 1,739.50 ms. Not clean solve timings.
- On Menger, mesh-to-hull made 46,744,000 of 50,352,783 triangle tests (92.83%). It took 1,318.24 ms of query time. The opposite direction accounted for 861.13 ms of build time. Across fixtures, 99.26–99.72% of queries exited after finding a triangle at or below the inherited maximum.
- Merge wrote 678,922 / 44,803 / 9,383,615 unused IDs (teapot / frame / Menger). Both point-only variants preserved exact samples and RNG on 40 directed cases, and all ten adopted shapes, fit, and native checks. Windows Fast 102/102 and Debug 84/84. Branch-free variant also preserved teapot cache ranges and Windows export names and ordinals.
- Nullable sampler: frame clean wall +2.45% and +17.16%, CPU +3.16% and +12.76%; spread large. Branch-free shared sampler: Menger wall +10.45%/+5.56%, CPU +9.13%/+5.62% across two interleaved blocks. Caused by which change or host effect not isolated. No speed win; do not adopt either sampler change. Restored production to `c9fad78`.
- Next candidate: measure whether testing the previous successful triangle of the same directed pass can short-circuit a query before touching the tree. Use the unchanged traversal when the hint does not prove the inherited bound. Test scores and complete outputs exactly before clean timing. Defer build changes and KD removal.
- Evidence: `build/bench/triangle-bvh-profile/`. `profile/summary.json` has separate timings and counter totals. Clean summaries: `clean-cold/`, `frame-cold-repeat/`, `specialized-cold/`. Both sampler patches and validation logs retained there.
