---
"id": "01a27b42-f9fb-7aa9-9b0a-afcec2e6b51f"
"name": "add-experimental-c-hull-backends"
"created_at": "2026-12-15T19:51:56.667Z"
"desc": "Add opt-in Box3D, libqhull_r and convhull_3d hull adapters behind private deps."
"tags": []
"status": "review"
"priority": 0
---
## Outcome

Add three opt-in C hull backends so tests can compare them through the private dependency seam. Defer CGAL.

## Technical contract

- Pin upstream archives with lazy Zig dependencies. Default build does not fetch, compile, or link them.
- Add `deps_box3d_hull`, `deps_qhull_hull`, and `deps_convhull_hull` to private C99 `src/deps.h`. Accept borrowed strided double XYZ; append caller-owned double XYZ and outward local triangle indices. Report declined inputs and output exhaustion separately. Do not add solver dispatch or change Bullet/QuickHull roles in this slice.
- Link into the opt-in static build only. Preserve shared library, public API, solver defaults, and ordered baseline output.

## Acceptance

- `zig build test-hull-backends -Dexperimental-hulls=true` checks all candidates from strict C99. Exercise regular and declined clouds, usable triangle geometry, prefix-local indices, and output exhaustion.
- Default `zig build test` passes. Frozen cold corpus matches reference when run without experimental solver dispatch.
- Record versions and vendor limitations. No latency or quality ranking until solver comparison.

## Checks

- Windows Debug: default suite 20/20 build steps; no packages fetched into an empty local package directory. Opt-in strict C99 hull test 5/5.
- Windows ReleaseFast: opt-in suite 22/22. Direct tests cover tetrahedron, cube with a coplanar prefix, strided input, local triangle indices, winding, closure, containment, rejected clouds, and exhaustion recovery.
- Opt-in ReleaseFast benchmark, default solver dispatch: 12/12 frozen cold outputs exact. No candidate solver timings yet.
- Pins and limitations: [`bench/README.md`](../../bench/README.md#experimental-hull-builders).
