---
"id": "01a282ef-ac6c-78f9-a17d-974ba3abe521"
"name": "adopt-kd-query-point-snapshot"
"created_at": "2026-12-17T07:37:55.052Z"
"desc": "Keep query XYZ by value in the tested KD query state and verify exact production solves without changing public APIs or scratch ownership."
"tags": []
"status": "done"
"priority": 0
"depends_on": ["tasks/compare-kd-query-point-snapshot"]
---
## Outcome

Adopt the tested local XYZ snapshot in `KdQuery`. Preserve exact KD search and avoid repeated coordinate loads in the measured leaf loop.

## Technical contract

- Use the tested `score_kd3.c` from `compare-kd-query-point-snapshot`. Copy three coordinates only for a nonempty, nonzero-limit search. Use them for bounds, split selection, and leaf distance calculations with the tested FP grouping.
- Document the private `kd_nearest` query point non-overlap requirement. Audit scoring, replay, and test call sites. Tree rows stay borrowed. No change to shared frames, scratch growth/release, ordered result writes, or public interfaces.

## Acceptance

- Production kernel source matches the tested candidate. Verify the measured target retains the same assembly excluding file metadata.
- Run Windows solver checks and frozen cold exactness for teapot, Voronoi frame, and Menger. Installed headers and 14 export names and ordinals unchanged. Carry forward isolated replay evidence without a whole-solve claim.

## Result

`src/score_kd3.c` holds XYZ by value. One extra code line, no new control flow. `src/score_kd3.h` documents that the private query row does not overlap writable results or frames. In-tree callers already satisfy that condition, including queries borrowed from the tree's point rows. No change to frame layout or scratch allocation.

## Checks

- Production kernel source byte-identical to the tested candidate. Windows `znver4` Zig 0.17 `-O3` assembly identical except file metadata. The trace and 241,102-query replay evidence carry forward from the comparison.
- ReleaseFast `install test build-bench` 100/100 build steps; Debug `test` 82/82. Frozen teapot, Voronoi frame and Menger match ordered hulls, fit, and available probes.
- Installed headers byte-identical to the sibling-frame checkpoint; all 14 Windows exports retain names and ordinals. No Linux or threaded runtime claim.
- Evidence: `build/bench/kd-query-point/{production.s,production-fast.log,production-debug.log,production-frozen/,production-exports.txt}`. Frozen checks are not new solver timings.
