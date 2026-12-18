# Changelog

## Unreleased

### Added

- Reusable C99 mesh contexts for prepared geometry and scored cuts. Callers can vary run settings without preparing the mesh again.
- Native benchmark checks for ordered hull output, collision probes, and cold and warm solves.
- Restore opt-in OpenVDB repair. Auto repairs only after topology or intersection refusal, then qualifies the derivative before solving.

### Changed

- Build CoACD with Zig only. The opt-in OpenVDB profile uses an existing Windows x64 MSVC ABI package. The default build still needs no OpenVDB package.
- Classify each source vertex once per cut without allocating new scratch. Ordered Clip output is unchanged. See the [paired cold comparison](bench/serial-solver-update.md#follow-up-clip-comparison).
- Use explicit scratch for clipping, tree search, validation, and hull finalization. Release partition scratch before merge and release merge scratch before decimation and extrusion. Keep outputs and cut caches independently owned. The default build remains serial.
- Score merge samples against target triangles through a scratch-backed BVH. Reuse the previous triangle proof and cache split keys without changing the BVH score. Final hulls can differ from the older sampled-face scorer.
- Replace nanoflann with an allocation-free linear pair gate and a scratch-backed ordered 3D KD tree for partition scoring.
- Replace vendored Bullet with the fixed-scratch C99 ordered hull. Emit directly into final output buffers.
- Use fixed-arena C99 QuickHull for trial hulls. Preserve float predicates and ordered output. Keep the old C++ implementation for tests and benchmarks only.
- Use the local C99 cap triangulator with per-worker scratch. Remove the CDT submodule and duplicate benchmark solver.
- Remove Box3D, Qhull, and `convhull_3d` benchmark backends and the dormant spdlog integration. Keep the local manifold check and logging. The default Zig build remains independent of OpenVDB.
- Use the two-dimensional Sobol path for surface sampling. See the [serial solver update](bench/serial-solver-update.md) for dependencies and measured results.

### Fixed

- Release owned KD-tree pool blocks and legacy mesh-array descriptors.
- Build the native CLI against the current decomposition entry point. Refuse forced repair consistently in builds without OpenVDB.
- Reject nonrepresentable cap seed triangles instead of entering the radius correction loop with an infinite center.
- Bound packed merge-pair indexing and skip extrusion faces whose side cannot be determined.
