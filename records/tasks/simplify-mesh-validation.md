---
"id": "01a28126-77ae-71e9-a96f-5d935d217665"
"name": "simplify-mesh-validation"
"created_at": "2026-12-16T23:18:31.598Z"
"desc": "Specialize the mesh intersection predicate and make validation BVH ownership explicit without changing manifold decisions."
"tags": []
"status": "review"
"priority": 0
"depends_on": []
---
## Outcome

Simplify the single float triangle-intersection predicate and its BVH caller.

## Technical contract

- Keep the BVH's float conversion, shared-point exclusions, split and traversal order, and manifold decisions. Keep the Möller attribution. Freeze coplanar, touching, crossing, degenerate, and disjoint cases before changing the predicate.
- Separate predicate specialization from BVH storage. Keep input vertices borrowed and immutable. Measure preparation separately from solve latency. Keep public APIs unchanged.

## Checks

- Storage slice complete: `BVH` takes two spans, borrows points, and copies only triangles for the existing partition. Both callers updated: production manifold check and benchmark fit BVH. `tests/check_validation_bvh.cpp` checks aliasing, unchanged source rows, partition and both intersection outcomes.
- Windows ReleaseFast with install and bench 80/80; Debug 62/62. Five frozen fixtures and ten probe rows matched. Linux install/bench 20/20, with five cold cases and eight probe rows exact against the adoption build. No preparation timing claim. Evidence: `build/bench/local-cleanup/`.

- Predicate slice complete: replace the 1,128-line template with 285 lines of strict C99 source and header. No shared-vertex modes or 3D endpoint writes. Preserve guarded float math, coplanar and near-degenerate behavior, interval order, and Möller attribution. C returns explicit statuses; the BVH preserves both legacy error messages and shared-point exclusions.
- The directed crossing, disjoint, coplanar, touching, and degenerate checks pass, including exception translation. `tests/check_triangle_intersection.cpp --digest` matched `22d0457` on 240,000 directed cases per build: Windows native, Linux `core2` and `znver4`. Linux `znver4` UBSan digest exact. Candidate and oracle builds use the same CPU and optimization. To rebuild the oracle, extract `git show 22d0457:src/intersection.h` under `build/` and compile the test with that include directory and `-DCOACD_INTERSECTION_REFERENCE`.
- Final Windows Debug 64/64; ReleaseFast with install/bench 82/82. Seven frozen fixture reports and ten probes match. Linux install/bench 20/20; five cold cases and eight probes match.
- Preparation only vs the committed borrowed-BVH build, six ABBA/BAAB blocks per mesh: teapot −2.3%, frame +0.2%, Menger +1.5%. Prepared geometry and bounds hashes exact. No general speedup claim. Windows archive 618,308 → 617,674 B. Raw replays, timings and build logs: `build/bench/local-cleanup/triangle/`.

## Pickup

Continue with [Clip](convert-clipping-to-explicit-scratch.md). Keep the pure C predicate and BVH ownership slices together in mesh validation review.
