# Changelog

## Unreleased

### Added

- Reusable C99 mesh contexts for prepared geometry and scored cuts. Callers can vary run settings without preparing the mesh again.
- Native benchmark checks for ordered hull output, collision probes, and cold and warm solves.

### Changed

- Reduced work and allocation traffic in clipping, hull search, scoring, and merge. Default build remains serial.
- Reduced vendored hull and nearest-neighbor source and replaced the general Sobol sampler with the two-dimensional solver path.

### Fixed

- Release owned KD-tree pool blocks and legacy mesh-array descriptors.
- Build the native CLI against the current decomposition entry point.
