# Serial solver update

Matched comparison endpoint: `e0206da`. The [follow-up Clip comparison](#follow-up-clip-comparison) uses a later baseline. Local geometry kernels replace the old production dependencies. CoACD remains a C++20 host with a C99 API and serial defaults. The triangle merge scorer is the deliberate scoring change; the later BVH tuning preserves its output.

## Dependencies and kernels

- **Cap triangulation:** [Local C99 CDT kernel](../src/cdt/cdt_cap_arena.c) consumes ordered projected points and constraints. The [adapter](../src/deps_cdt.cpp) separates geometric decline from shortage. Partition workers reuse [cap scratch](../src/cdt_workspace.h) through Clip. No vendored CDT submodule in the default build. See the [cap port record](cdt-c99-surface.md) for order and predicate checks.
- **Ordered hulls:** [Fixed-scratch C99 hull](../src/deps_local_hull.c) replaces the Bullet production path. The adapter measures output and emits ordered vertices and triangles into final buffers. The host handles growth and keeps outputs independent of scratch.
- **Trial hulls:** [Fixed-arena C99 QuickHull](../src/deps_quickhull_arena.c) preserves the float path and ordered emission. It falls back to the local ordered hull only on geometric decline, not a scratch shortage. The [old C++ QuickHull](../src/quickhull/QuickHull.cpp) is test and benchmark only.
- **Distance:** [Local 3D KD kernel](../src/score_kd3.c) replaces nanoflann for partition face scoring. Borrow sample rows and preserve ordered top-ten neighbors and ties. The pair gate scans vertex distances without building a tree. MCTS trial scoring still uses the volume term.
- **Other paths:** Keep the specialized [2D Sobol sampler](../src/deps_sobol.cpp). Production no longer compiles Box3D, Qhull, `convhull_3d`, or spdlog paths. Box3D is used separately to validate exported hulls. The default build does not use OpenVDB; [optional repair](../README.md#optional-openvdb-repair) uses it before the solver. Keep kernel provenance and license notices.

## CoACD changes

- [Clip](../src/clip.cpp) uses borrowed rows, a sparse source-vertex lookup, and reusable cap scratch. It keeps ordered stitching and child ownership. [MCTS](../src/mcts.cpp) uses compact choice rows and shared path scratch, with typed mesh storage and host-owned RNG.
- [Validation](../src/mesh_validation.cpp) uses borrowed vertices, a triangle permutation, reused edge storage, and the [local C99 intersection test](../src/triangle_intersection.c). This validation BVH is distinct from the merge BVH.
- [Partition and finalization](../src/process.cpp) have separate lifetimes. Release partition search and KD backing before merge. Carry ordered hull scratch and sample capacity into merge when needed; release source part meshes and merge scores before decimation and extrusion. Cut cache and output hulls own their data and outlive scratch.
- [Merge](../src/merge.cpp), [decimation](../src/decimate.cpp), and [extrusion](../src/extrude.cpp) use scoped scratch and plain row operations for pair costs, edge costs, and overlap staging. Keep host control of growth, fallback, publication, and iteration order.
- [Merge scoring](../src/merge_score.cpp) measures both sets of source samples against actual target triangles. The BVH borrows mesh rows, uses one retained block per worker, and rewinds after each direction. Reuse the last triangle that proves the current bound; on a miss, walk the same tree. Cache AABB midpoint keys for median selection. Keep the volume term and partition's sampled-face scorer unchanged.

Installed C and C++ interfaces, CLI defaults, and Windows export names and ordinals were preserved. No SI ingress conversion or threaded runtime comparison in this update.

## Matched cold comparison

Four production revisions, same Windows x64 host (Ryzen 5 7600), Zig `0.17.0` ReleaseFast `znver4`. Dec 15 benchmark overlay aligns fit and export checks; the solver is unchanged. Use the [standard cold settings](README.md#timing-and-cache-scope): seed `0`, threshold `0.12`, eight hulls, 32 vertices per hull. Two rotated forward/reverse blocks, four fresh processes per revision and fixture, 96 completed solves on six fixtures. Process CPU includes qualification, fit and export. Box3D runs outside both timers.

Median cold solve wall time in seconds. Public fixtures only; the aggregate also includes one local holdout.

| Fixture | Dec 15 `0b98f0c` | Final KD `ed0f7e1` | First BVH `c9fad78` | Tuned BVH `e0206da` | Total wall change |
| --- | ---: | ---: | ---: | ---: | ---: |
| Teapot | 2.013 | 1.638 | 1.268 | 1.165 | −42.11% |
| Voron frame | 1.870 | 1.433 | 1.439 | 1.432 | −23.44% |
| Menger | 20.856 | 17.354 | 12.040 | 10.713 | −48.64% |
| Tea lid | 0.709 | 0.574 | 0.488 | 0.457 | −35.49% |
| Spot | 1.087 | 0.845 | 0.706 | 0.670 | −38.36% |

- **Cumulative:** Wall time fell 23.44–48.64%; process CPU fell 22.31–47.71%. Final KD beat Dec 15 wall time by 16.79–23.61%. The merge scorer switch cut Menger wall time by another 30.62% versus final KD. Voron wall time did not improve at that switch.
- **Exact BVH tuning:** Versus first BVH, tuned Menger used 11.02% less wall and 10.37% less process CPU. Teapot used 8.10% less wall and 7.19% less process CPU. Both blocks agreed on direction for both fixtures. Voron tuning did not show a clear gain.
- **Quality:** 40/40 smoke solves and 96/96 cold solves passed hard hull and native checks, including applicable frozen probes. Dec 15 vs final KD and first BVH vs tuned BVH were each exact on all ten smoke fixtures. The only changed outputs appeared at the KD-to-BVH switch: Menger and one local holdout. Menger missed RMS improved by 4.08%; excess p95 grew by 5.51%. Native cooking does not establish identical contact behavior. Teapot probes cover only the frozen forward rays.
- **Memory:** On Menger, median peak working set fell from 182.51 to 172.89 MiB and peak private commit from 238.26 to 226.53 MiB from Dec 15 to tuned BVH. These are process peaks, not arena capacity. Cached midpoint keys add 1.50 MiB to the largest Menger BVH scratch request compared with first BVH.

Do not generalize to warm calls, other hardware, seeds, input populations, or thread modes. Setup, build and query diagnostics, allocation traffic, and process peaks are distinct measures. Local raw evidence and the runbook are under `build/bench/recent-serial-comparison/`; private inputs and hashes are not in this report.

## Follow-up Clip comparison

Compared `342b75c` with `965c7ec` on Windows x64, Zig 0.17 ReleaseFast, MSVC ABI. Cold solver wall time fell 7.45–10.66% on three repaired meshes and 2.92–3.37% on two valid-mesh controls. All 20 paired runs improved. The existing scratch byte stores the input plane side and output membership; full-precision shadow matched all 17,612 Clip calls. Remesh time is not part of the solve clock. Do not combine these figures with the earlier benchmark or extrapolate to Workbench defaults. See [settings and checks](../records/tasks/compare-packed-clip-plane-sides.md).

## Not adopted

The trial QuickHull [threshold cache](../records/tasks/compare-trial-hull-face-threshold.md) and [staged face planes](../records/tasks/compare-trial-hull-staged-planes.md) matched ordered output but did not show a repeatable cold solve win. Neither changed production code.

Sample BVH did not improve solve timing. Point-only merge sampling was exact but had repeated timing regressions. Partitioning triangle IDs instead of full BVH rows was exact but increased build cycles in both run orders. Keep these as experiment records, not runtime options.
