---
"id": "01a28126-77ae-71e9-a96f-5d935d217665"
"name": "simplify-mesh-validation"
"created_at": "2026-12-16T23:18:31.598Z"
"desc": "Specialize the mesh intersection predicate and make validation BVH ownership explicit without changing manifold decisions."
"tags": []
"status": "doing"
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

## Pickup

- `src/intersection.h` still uses the original templated predicate. Next: freeze float-only predicate decisions and exception behavior on both targets, then specialize independent of BVH storage. Production filters shared points first. Preserve existing tolerance, coplanarity and near-degenerate behavior; do not select a different intersection algorithm in this slice.
- This task stays `doing` until predicate specialization and verification finish. Continue with [Clip](convert-clipping-to-explicit-scratch.md) only after mesh validation.
