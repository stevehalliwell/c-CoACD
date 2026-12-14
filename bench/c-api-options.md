# CLI solver options at the C boundary

Status: context API implemented. The existing one-shot C ABI remains unchanged. `main.cpp` parses CLI options into `Params` (`src/config.h`). CLI and C++ currently enter `Compute` separately; C99 calls the C++ wrapper with several fixed values.

## Proposed split

- **Prepare:** ordered mesh arrays, preprocessing mode, prep resolution. DualMC threshold is repair-only; unsupported in the Zig build. Preserve manifold checks. Input file name is not geometry identity.
- **Search init:** PCA, seed, volume cost weight (`-k`), sampling resolution (`-r`), approximation mode, MCTS nodes/iterations/depth, cut axes. PCA changes search space and recovery transform. Key scored cuts on all of these settings and on prepared geometry and bounds. A change requires fresh scores and cut decisions. Bind future workspace limits at init, not to a slider.
- **Per run:** threshold, real-metric mode, merge and hull cap, decimation and vertex cap, extrusion and margin. These change split traversal or finalization without invalidating existing scored cuts. Warm runs still clip and finalize. Do not infer final-output cache validity from scored-cut reuse.
- **CLI only:** input path, output paths, remesh export, split-file export. C accepts arrays and returns caller-owned buffers.

One C context owns prepared data, immutable search settings, cuts, and future scratch. Duplicate a prepared mesh into another independent context, optionally changing search settings. No borrowed input or source-context lifetime dependency. Copies start with empty scored cuts; vary threshold within each context to reuse its cuts. Keep committed C settings and symbols unchanged; evolve the unpublished cache API.

## Compatibility and verification

- CLI defaults differ from C99: CLI `0.05`, uncapped, no decimation, wall-clock seed; C99 `0.12`, 8 hulls, 32 vertices per hull, decimation on, seed `0`. Set all inputs explicitly for parity tests.
- Fixed `-dt` to set only the vertex cap and `-c` to parse a signed cap. The Zig CLI rejects `--dualmc-threshold`; both C and CLI reject forced preprocessing in the Zig build.
- Box approximation computes bounds from the points it receives, including temporary finalization meshes. Extrusion follows decimation and can increase vertex count. The context API treats solver targets and output capacity separately.
- Compare cold, prepared-only, fresh cuts, and warm C output as ordered packed floats and hull spans. Compare CLI geometry before text formatting. Expect exact matches at the same valid settings; test PCA, real-metric scaling, nondefault search settings, finalization options, and the loose-to-tight cache transition.
- Output capacities are not scratch bounds. Partition frontier, clipping, MCTS, and the merge matrix have separate costs. Measure before specifying capacity or claiming allocation-free execution.

Verified: static and shared C99 tests, MSVC using the installed DLL, clone parity after destroying the source, real-metric threshold conversion, merged box bounds, and CLI box/OBJ/WRL/split exports. Five original C++ benchmark cases retained exact ordered output hashes. Full CLI-versus-C coverage for every option combination is not measured.

Evidence: `main.cpp` parser and normalization, `public/coacd.cpp` preparation/recovery, `public/coacd_c.cpp` validation and packing, `src/mcts.cpp` search, `src/process.cpp` partition and finalization. Configuration audit reviewed independently in Herdr. No private fixtures inspected.
