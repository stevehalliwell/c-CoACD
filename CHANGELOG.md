# Changelog

## Unreleased

### Added

- Reusable C99 mesh contexts for prepared geometry and scored cuts. Callers can vary run settings without preparing the mesh again.
- Native benchmark checks for ordered hull output, collision probes, and cold and warm solves.

### Changed

- Reduced work and allocation traffic in clipping, hull search, scoring, and merge. Default build remains serial.
- Replaced vendored nearest-neighbor code with an allocation-free linear pair gate and a scratch-backed ordered 3D KD tree for partition scoring.
- Score merges by measuring samples against target triangles through a scratch-backed BVH. Merge costs and final hulls can differ from the previous sampled-face scorer.
- Replace vendored Bullet with the fixed-scratch local hull port. Emit directly into final output buffers.
- Use the fixed-arena C99 QuickHull port for trial hulls. Preserve float predicates and ordered output. Keep the vendor implementation as a test oracle only.
- Use the local C99 cap triangulator in static and shared builds. Remove the CDT submodule and duplicate benchmark solver.
- Remove Box3D, Qhull, and convhull_3d benchmark backends, and dormant OpenVDB and spdlog integrations. Default validation and logging behavior are unchanged.
- Replaced the general Sobol sampler with the two-dimensional solver path.

### Fixed

- Release owned KD-tree pool blocks and legacy mesh-array descriptors.
- Build the native CLI against the current decomposition entry point.
- Reject nonrepresentable cap seed triangles instead of entering the radius correction loop with an infinite center.
