---
"id": "01a27ae2-9bcc-7137-a2d5-be91cbcd37fc"
"name": "remove-leaked-dependency-types"
"created_at": "2026-12-15T18:06:41.100Z"
"desc": "Remove vendor types still embedded in core data and scratch after call isolation"
"tags": []
"status": "done"
"priority": 0
"depends_on": ["tasks/put-dependencies-behind-c99-interface"]
---
## Outcome

Remove vendor types that still leak through core structs or headers after dependency calls move behind `deps.h`. Keep this separate from migrating call sites.

## Inventory at `5c96f9e`

- **QuickHull: vendor types leak.** `src/hull_workspace.h` defines `deps_quickhull_workspace` with `quickhull::QuickHull<float>` and `Vector3<float>`. `MctsWorkspace` in `src/mcts.h` embeds it by value; `src/process.cpp` embeds that in the partition worker. `model_obj.h` only forward-declares the type.
- **nanoflann: backend layout leaks.** `src/cost.h` embeds a concrete `deps_score_workspace` in `ScoreScratch`. It exposes the two `PointCloud<double>` buffers and PMR index backing through `process.h`. `PointCloud` is first-party but its `kdtree_*` accessors live in `shape.h`. The actual nanoflann tree type is already backend-only. Sample points and face IDs in `ScoreScratch` belong to scoring, not the index backend.
- **Bullet and CDT:** no vendor type found in core headers. `deps_xy`, `deps_edge`, and row/output descriptors are intentional C99 boundary types. Optional OpenVDB/spdlog remain separate.
- **Sobol:** no vendor type leak. The first-party Sobol step now uses `deps.h`; the legacy implementation stays a test oracle. The common prefix lookup remains inline.

## Reach before the cleanup

Default-build include scan: 12 non-adapter core, public, and CLI translation units. QuickHull headers reach 2 (`mcts.cpp`, `process.cpp`). `cost.h` exposes the index backing to 7; `shape.h` exposes the first-party dataset adaptor to 11. None include the nanoflann, Bullet, or CDT vendor headers. Core passes workspace references or pointers but does not call vendor methods on them.

## Technical contract

- Hide QuickHull and nanoflann workspace layouts. `deps.h` declares create/destroy for opaque workspaces. Existing first-party search and scoring structs own handles, created on first use and reused for the worker lifetime. Do not allocate a workspace per hull or per score.
- Keep samples and face IDs in `ScoreScratch`. Keep the existing XYZ dataset layout, index accounting, arena lifetime, float conversion, hull fallback, ordered emission, and empty behavior inside the adapters. No geometry type changes.

## Acceptance

- Core compile dependencies no longer include vendor headers or the private KD dataset adaptor. A strict C99 test creates, reuses and destroys each handle. Reuse matches the vendor hull oracle and preserves score bits and RNG state.
- Frozen hull bytes match. Check Debug/ReleaseFast and public static/shared callers. Do not claim unchanged latency without clean cold comparisons.

## Checks

- After the cleanup, 0 of 12 non-adapter core/public/CLI translation units include vendor geometry headers or the private KD dataset adaptor (`zig c++ -MM`).
- Debug and ReleaseFast tests 20/20 each, including strict-C99 handle reuse and recovery after output exhaustion. QuickHull adapter matched its ordered oracle on 2,000 cases. Score scratch reuse preserved score bits and RNG. Three standalone KD probes passed. Install 12/12.
- 12/12 frozen ordered outputs exact, including prepared/scored-cut comparisons. Serial allocation diagnostic against `5c96f9e`: cube +1 ordinary request / 72 B; L-prism, torus, and teapot body each +2 / 584 B. All four outputs exact. Extra requests match lazy workspace ownership, not a per-hull or per-score allocation. No latency claim.
