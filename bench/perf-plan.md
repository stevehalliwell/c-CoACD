# Decomposition performance branch

Target: 100× where measurements support it. Measure cold solves, warm scored-cut reuse, and any final-output lookup separately. Do not count a lookup as decomposition. Hold collision quality constant with [the exact and equivalent gates](README.md).

## Work order

1. Remove unreachable first-party code. Require no callers across CLI, C ABI, C++ API, benchmark, and tests. Do not delete live options or exported entry points because the current benchmark skips them. Treat unsupported build variants separately from unused helpers.
2. Cover all solver CLI options from C. See [option and lifetime audit](c-api-options.md). Separate stable preparation, search configuration, and capacity limits from per-run settings. Keep file paths and output formatting in the CLI. Verify the same settings through CLI and C, including exceptions such as real metric units and disabled preprocessing. Preserve existing ABI and defaults unless explicitly changed.
3. Extend baseline. Keep generated controls, publishable fixtures, and private fixtures distinct. Stage public inputs with source URL, license, source hash, input hash, and preparation recipe. Keep derivatives separate. Pin private inputs locally, report only anonymous IDs and approved aggregates. No private paths, source hashes, geometry, or raw logs in public artifacts. Publish measurements only after license and output review.
4. Remove work first: redundant scoring, copies, allocations, repeated index builds. Keep RNG and geometry order for the exact gate. Report changed geometry separately only after the equivalent gate passes with predeclared limits.
5. Flatten measured hot-path data into arrays and indices; compare AoS and SoA against actual access patterns. Do not rewrite classes outside the hot path just for style.
6. Use SIMD to do several independent checks per loop iteration: one lane per candidate, query, or triangle. Do not count putting one point's x/y/z in a register as this batching strategy. Compare against scalar on the same layout; verify ordered outputs, handle tails, inspect emitted instructions, and measure end-to-end. Do not assume FMA, reduced precision, or changed reduction order preserve the exact gate.
7. Move hot-loop scratch toward one reserved backing per worker, committing capacity on demand. Measure high-water marks first. Keep exact allocation reductions even when timing overlaps; record the retained memory cost. Keep prepared data, cached scores, and outputs outside reset scopes. Reset after the last consumer. Count backing allocations, requests, spills, and peak live bytes. Preserve larger inputs with an explicit, measured spill path unless an input limit is agreed. Claim allocation-free only for the scope measured to make zero runtime heap calls.

## Data and cost

- Target measured so far: Windows x64, Ryzen 5 7600, single-threaded Zig 0.17 build. Record CPU target and optimization flags for each comparison.
- Input: ordered indexed triangles. Preparation owns its copy; the C boundary borrows arrays only during setup. Output: ordered convex hull descriptors and contiguous points; C caller owns output storage. Cache identity includes geometry and settings that affect scored cuts.
- Smoke range: generated controls and 3,712–8,432-triangle teapot fixtures. Keep Spot, public repaired meshes, and anonymous private repaired meshes in separate cohorts. Reject non-manifold input before timing; record timeouts, capacity errors, and other failures separately.
- [First profile](results.md): clipping, scoring, and convex-hull construction dominated cold solves. Warm path spent most time in finalization, chiefly Hausdorff scoring. Inspect counts and access patterns before picking new data layouts. No speedup expected or claimed from dead-code deletion alone.
- Assumption: repeated queries usually change threshold and output caps, not geometry or search configuration. Check real usage before trading memory for more retained state.
- Budget by mode. Repaired Voron needs about `52 ms` cold for 100× against the accumulated-comparison baseline. Standalone preparation measured `52.44 ms` after the BVH and edge-table changes. Preparation alone consumes that budget on this fixture. Prepared and warm targets exclude preparation, not finalization.

## First verified slice

Removed 321 lines of unused first-party helpers and declarations, including retired MCTS refinement, debug exporters, and unused model routines. Kept exported APIs, active CLI options, and dormant build variants. Ordered hull hashes match the existing baseline on all five fixtures. Static C99, shared C99, MSVC DLL caller, and CLI exports passed. No speedup claimed.

## Next baseline and candidates

C context and clone verified; see the [C API audit](c-api-options.md). Keep this boundary stable during the first optimization passes.

Identical-build check: three runs per case, two batches on native `fast`. Cube, L-prism, torus, and lid matched exact output hashes. Cold medians moved `+1.3%`, `+1.3%`, `+18.1%`, and `−4.5%` respectively. Do not attribute changes of this size to code without better-controlled repeated measurements. The full second batch timed out at the harness command limit; no teapot-body timing comparison from it.

Public holdout: Spot (5,856 triangles) passed manifold qualification, both probes, and exact replay across three repetitions. Cold median `2,777 ms`, warm scored-cut median `501 ms`; the earlier cache fill took `3,301 ms`. No optimization applied. [PaMO screening](pamo-evaluation.md) produced manifold derivatives of two heavy public candidates. Use a separate repaired-input timing cohort with pinned derivative bytes. PaMO replay did not reproduce exact geometry. Calibrate probes and drift limits before claiming collision equivalence with the originals.

Private Workbench qualification and derivative checks stay local. See [private staging](README.md#private-workbench-fixtures).

Run holdout fixtures before keeping a candidate. See the [experiment log](perf-experiments.md) for changes, exact/equivalent results, sample timings, memory cost, and keep/revert decisions.

The direct [original fork comparison](perf-experiments.md#54--direct-comparison-with-the-original-zigc99-fork) measured `2.26×–2.65×` cold on torus, teapot parts, and public repaired fixtures. This is not the `100×` target. See [remaining experiments](perf-backlog.md) for the proposed work order and stop rules. Prioritize removing queries and candidate cuts over SIMD or allocator tuning for latency.

## Reference

- [Mike Acton's data-oriented operating rules](https://github.com/macton/nagent/blob/00e466a1b48d6a2ea6e181745ff3b49dcc1a4130/context/data-oriented-design.md). Start with measured data, ownership, access patterns, and costs. Remove or amortize work before changing layout. Specify batch contracts, bounds, and failure behavior; justify pointers in hot paths. File unresolved subsystem choices under `issues/`.
- [Acton's collision-solver optimization case study](https://github.com/macton/differentiable-collisions-optc/tree/c5bdd59366f9e3563c2a4731dd9f89424ddc7b19). Prove the harness against an identical build first; pin inputs; keep an independent quality check and held-out workloads. Log rejected experiments as well as wins. Its biggest gain was replacing the expensive algorithm, not SIMD alone. The reported 102× is specific to its committed workload and not a forecast for decomposition.
