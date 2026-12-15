# Changelog

## Unreleased

### Added

- Reusable C99 mesh contexts for prepared geometry and scored cuts. Callers can vary run settings without preparing the mesh again.
- Native benchmark checks for ordered hull output, collision probes, and cold and warm solves.

### Changed

- Reduced work and allocation traffic in clipping, hull search, scoring, and merge. Default build remains serial.
- Replaced vendored nearest-neighbor code with an allocation-free linear pair gate and a scratch-backed ordered 3D KD tree for face scoring. Retained original hull builders and frozen hull output.
- Reduced vendored hull source and replaced the general Sobol sampler with the two-dimensional solver path.

### Fixed

- Release owned KD-tree pool blocks and legacy mesh-array descriptors.
- Build the native CLI against the current decomposition entry point.
