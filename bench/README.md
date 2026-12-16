# Native CoACD benchmark

Run from repository root with Zig 0.17. `zig build bench --release=fast` runs cube, L-prism, and torus controls. No downloads or Workbench process required. See [first results](results.md) for cache reuse, hot spots, and build comparisons. Timings use the C++ interface. To verify cache reuse across the C ABI, run `zig build test --release=fast`.

## Public fixtures

Optional Node 22+ stages the meshes. The [staging script](../scripts/stage-bench-assets.mjs) pins source URLs, source SHA-256, and benchmark OBJ SHA-256.

- [Poly Haven `tea_set_01`](https://polyhaven.com/a/tea_set_01), [CC0](https://polyhaven.com/license). Extract the teapot body (node 5; 4,214 vertices, 8,432 triangles) and lid (node 9; 1,858 vertices, 3,712 triangles) separately. Apply node translation and weld exact position matches in triangle traversal order. No geometric repair, rounding, or triangle reordering.
- [Keenan Crane's Spot](https://www.cs.cmu.edu/~kmcrane/Projects/ModelRepository/), free for any use under the repository dedication. Stage the geometry-only OBJ unchanged from the pinned [TU/e mesh collection](https://github.com/tue-alga/meshes/tree/012319c30ca96706a8630e10e65c0233a62d0410). 2,930 vertices and 5,856 triangles. Use it as an organic holdout when tuning against the teapot and generated controls.

```bash
node scripts/stage-bench-assets.mjs
mkdir -p build/bench
corpus=(
  --mesh tea-pot build/bench-assets/tea-pot.obj
  --probe tea-pot mouth clear -.346 .15 .06 -.346 .055 .06
  --probe tea-pot bottom blocked -.346 -.02 .06 -.346 .035 .06
  --mesh tea-lid build/bench-assets/tea-lid.obj
  --probe tea-lid beside-knob clear -.385 .18 .06 -.385 .148 .06
  --probe tea-lid knob blocked -.346 .18 .06 -.346 .144 .06
  --mesh spot build/bench-assets/spot.obj
  --probe spot leg blocked -.45 -.5 0 -.23 -.5 0
  --probe spot underbody clear -.6 -.62 .34 .6 -.62 .34
)
zig build bench --release=fast -- --repeat 3 "${corpus[@]}" > build/bench/fast-native.tsv
zig build bench --release=fast -Dcpu=baseline -- --repeat 3 "${corpus[@]}" \
  --reference build/bench/fast-native.tsv \
  --max-fit-delta cube 0 --max-fit-delta l-prism 0 --max-fit-delta torus 0 \
  --max-fit-delta tea-pot 0 --max-fit-delta tea-lid 0 --max-fit-delta spot 0 > build/bench/fast-baseline.tsv
```

`--mesh ID FILE.obj` accepts geometry-only OBJ (`v`, triangular `f` with positive vertex indices, comments). Manifold check runs before timing. Add `--qualify-only` to skip all timed solves, fit, probes, and cache checks. It returns nonzero if any fixture fails. `qualified` rows contain ID, vertex count, triangle count, and ordered mesh SHA-256. Do not repair in place: give a repaired derivative its own ID, recipe, and hash. Suzanne, the combined teapot body/lid, and the TU/e Császár torus export failed manifold qualification and were not timed.

## Private Workbench fixtures

[Local staging script](../scripts/stage-workbench-fixtures.mjs) reads an existing Workbench `corpus.json`, verifies source hashes, and converts its GLBs to anonymous OBJs. It applies the recorded root rotations/translations, welds exact position matches, and preserves triangle order. Multi-root assets also get separate component IDs. It neither repairs geometry nor replaces existing outputs.

```bash
node scripts/stage-workbench-fixtures.mjs "$workbench_root" "$workbench_corpus"
args=()
for file in build/bench-private/private-*.obj; do
  id=${file##*/}
  args+=(--mesh "${id%.obj}" "$file")
done
zig build bench --release=fast -- --qualify-only --no-controls "${args[@]}" \
  > build/bench-private/qualification.tsv 2> build/bench-private/qualification.log
```

Keep `build/bench-private/` local. Do not publish the manifest, raw reports, hashes, or geometry. Keep rejected meshes out of timing runs. Qualify repaired derivatives separately; check source-to-derivative surface drift and fixture-specific collision probes before accepting them. See the [PaMO repair evaluation](pamo-evaluation.md).

## Repaired-input timing cohort

Keep repaired assets separate from their originals. [PaMO corpus manifest](pamo-corpus.json) pins two local public derivatives. Geometry is not bundled; see [PaMO results](pamo-evaluation.md) for provenance and drift. Time only CoACD on saved OBJs, not PaMO. Manifold qualification does not establish collision equivalence with the original. Do not publish ungraded results as collision-quality wins.

```bash
node scripts/run-bench-corpus.mjs BENCH_EXE MANIFEST OUTPUT_DIR --repeat 3 --timeout 180
node scripts/run-bench-corpus.mjs CANDIDATE_EXE MANIFEST COMPARE_DIR --repeat 3 --timeout 180 \
  --reference OUTPUT_DIR
```

`--help` shows manifest format. Pin OBJ bytes with SHA-256 and record probes before comparing variants. Run one process per case, serially. Keep timeouts separate from completed `case` reports. For expensive cases, set `coldOnly: true` in the manifest or add `--cold-only` for the whole run. It retains exact and quality checks but skips prepared solves, scored-cut timings, and the cache-range check. Use new output directories for reruns; keep private manifests and reports under `build/bench-private/`.

## Timing and cache scope

Fixed seed `0`. Threshold `0.12`; hull cap `8`; vertex cap `32` per hull; sampling resolution `1000`; MCTS nodes/iterations/depth `10/60/2`. Merge and decimation on; PCA, extrusion, real metric, and external preprocessing off. Automatic cut axes. `--repeat` accepts `1..10` (default `3`). Run variants serially on the same machine with the same arguments. Keep raw samples and inspect run-to-run variation before attributing small differences to a build flag.

- `cold`: normal C++ API call with no prepared mesh or cut cache. Includes in-call normalization and manifold check.
- `prepare`: standalone `PrepareMesh` call. `prepared`: solver call with prepared input, no scored cuts.
- `cut-fresh`: prepared input with empty scored-cut cache at target threshold. `cut-fill`: independent cache filled at `0.08`. `cut-warm`: reuse those scored cuts at `0.12`. Compare `cut-fresh` and `cut-warm` to isolate reuse; include `cut-fill` when estimating cost from an empty cache.
- `sample` rows carry total wall time in ms. Cache-enabled calls also report partition and finalization in whole ms, new cut searches, and reused cut decisions (not score-only hits). `median` rows summarize per-mode samples. Mesh IO, serializing/hash checks, probes, and fit evaluation stay outside timers.
- `range` tests one different setting inside the reported range against a fresh cold run. It is a check, not an exhaustive range proof. No finalized-output lookup is timed as decomposition.
- `build` gives Zig version, optimize mode, and effective CPU model. `error` rows and non-passing `case` rows are not evidence of speedups. Do not use timings from a case that aborts before grading.

## Call graph and type usage

[Native symbol audit](native-symbol-usage.md): call graph, type-use locations, unresolved references, removal decisions and replay command.

[Dependency surfaces](dependency-surfaces.md): production call sites, cold call counts, buffer ownership, and candidate C boundaries.

## Score backends

Production uses an allocation-free linear 1-NN pair gate and a scratch-backed 3D KD tree for ordered 10-NN face scoring. Tied 1-NN IDs do not reach the solver. Tied 10-NN IDs can select different triangles; preserve their order and squared-distance bits.

- `zig build test-deps-score`: frozen scores and ordered-neighbor digests, fixed scratch, injected failures, and reuse.
- `zig build bench-deps-score --release=fast -- -tsv`: whole score calls. Includes 34×34 and 257×263 pair gates and 2,000 face samples per side. Reuse retains storage, not built trees.
- `zig build bench-deps-score-memory --release=fast`: separate `new`/`delete` meter. Counts requested C++ payload only, not allocator overhead, stack, pages, or process memory.

The four-way comparison is historical. Retired binaries and comparison tools are not part of the build. Old vendor-only probes in experiment notes require a pre-removal tree; archived measurements do not describe current code. Frozen score and ordering tests remain in the current build.

### Pair-gate scaling

Capture one cold mesh at a time, using a new absolute output path for each. The capture records both hull point counts, exact score bits, and ordered XYZ rows. It stops at 128 MiB. This serial diagnostic is not a timing run. Capture and replay files contain source-derived geometry; keep them in ignored `build/` paths.

```sh
COACD_SCORE_GATE_CAPTURE="$PWD/build/gate-tea-pot.bin" zig build bench -Dprofile-score-gates=true --release=fast -- --no-controls --cold-only --repeat 1 --mesh tea-pot build/bench-assets/tea-pot.obj
zig build score-gate-replay --release=fast
python scripts/measure-score-gate-scale.py --exe zig-out/bin/score-gate-replay.exe --out build/gate-replay build/gate-tea-pot.bin
```

Pass one or more captures. On non-Windows, omit `.exe`. `--baseline-exe` optionally compares a saved replay executable. `summary.json` records per-mesh percentiles, larger-side counts, and timing for deterministic real and synthetic pairs. Zero-distance calls are separate because linear scan exits early. Replay validates exact scores outside timing; a two-way run alternates backend order. Gate timings alone do not measure cold solver latency.

## Fixed-scratch local hull

```bash
zig build test-local-hull --release=fast
zig build bench --release=fast
```

The local hull is the only ordered hull implementation. QuickHull still handles trials; its decline takes the local path. Tests check frozen ordered output from 268 inputs, alignment, exhaustion, and reuse. No live Bullet oracle is linked.

The kernel prepares the hull in one aligned fixed-size scratch span, reports exact counts, and emits directly to the caller's fixed output buffers. It does not allocate. The solver grows slabs only between attempts and retains at most 1 MiB per worker; larger slabs are call-local. Report used scratch, reserved slab capacity, and process memory separately.

## Fixed-arena QuickHull

```bash
zig build test-quickhull-arena --release=fast
zig build bench-quickhull-arena --release=fast
```

Production trial hulls use the C99 arena. The vendor is a test and microbenchmark oracle only. Compare status and ordered rows, including degenerate cases. Test exact and short scratch, short outputs, and reuse after failure.

The isolated benchmark alternates both kernels over seven rounds per input. Each uses warmed scratch and fixed output buffers. TSV reports per-call nanosecond median/min/max and minimum arena capacity for that input. The harness reserves 4 MiB but passes only the minimum span during timing. Inputs are synthetic. Times exclude provisioning backing and do not measure cold solver latency.

### Whole-solver storage comparison

```bash
zig build build-bench --release=fast --prefix build/quickhull-comparison
```

Installs `bin/coacd-bench` (`.exe` on Windows) linked to the default static library. The arena adapter emits to final vectors, retains a lazy 1 MiB slab per worker, and retries larger hulls in temporary storage. For the vendor baseline, build `build-quickhull-storage-comparison` at `b5c3be1` and use its `coacd-bench`. Run identical `--cold-only` fixtures in interleaved fresh processes. Check ordered hull hashes before comparing times. Do not enable allocation counters in clean timings.

## CDT cap replay and arena

Capture one cold mesh per process to a new file. The capture stores projected XY, submitted one-based edges, status, and ordered triangle triples before cap filtering. Limit: 512 MiB per process. Keep captures under ignored `build/`; do not use capture runs for timing.

```bash
out=build/bench/cdt-cap-arena
zig build build-bench -Dcapture-cdt-caps=true --release=fast --prefix "$out/capture"
COACD_CDT_CAP_CAPTURE="$PWD/$out/frame.bin" "$out/capture/bin/coacd-bench" \
  --no-controls --cold-only --repeat 1 --mesh voron-frame-pamo-s123-r1 \
  build/pamo-setup/public/voron-drive-frame-weld-pamo-s123-r1.obj

python scripts/stage-cdt-cap-arena.py "$out/overlay"
zig cc -std=c99 -pedantic-errors -DNDEBUG -O3 -march=native \
  -c bench/probes/cdt_predicates.c -o "$out/predicates.o"
zig c++ -std=c++20 -fno-exceptions -Werror=unused-result -DNDEBUG -O3 -march=native -Isrc -Ibench/probes \
  -I"$out/overlay" -I3rd/cdt/CDT/include -c bench/probes/cdt_cap_arena.cpp -o "$out/cap.o"
zig c++ -std=c++20 -DNDEBUG -O3 -march=native -I. -Isrc -I3rd/cdt/CDT/include \
  bench/probes/cdt_cap_replay.cpp src/deps_cdt.cpp "$out/cap.o" "$out/predicates.o" -o "$out/cdt-cap-replay"
"$out/cdt-cap-replay" "$out/frame.bin"

# Clean warmed cap batches. Link no replay object or allocation counter.
zig c++ -std=c++20 -DNDEBUG -O3 -march=native -I. -Isrc -I3rd/cdt/CDT/include \
  bench/probes/cdt_cap_timing.cpp src/deps_cdt.cpp "$out/cap.o" "$out/predicates.o" -o "$out/cdt-cap-timing"
"$out/cdt-cap-timing" "$out/frame.bin" > "$out/cap-timing.tsv"

zig cc -std=c99 -pedantic-errors -O2 -Ibench/probes tests/check_cdt_edge_table.c -o "$out/check-cdt-edge-table"
"$out/check-cdt-edge-table"
zig cc -std=c99 -pedantic-errors -O2 -Ibench/probes tests/check_cdt_ring.c -o "$out/check-cdt-ring"
"$out/check-cdt-ring"
zig build test-cdt-partition test-cdt-bulk-order test-cdt-predicates --release=fast
zig build test-cdt-walk test-cdt-triangle-rows test-cdt-flips test-cdt-constraint-fan test-cdt-segment --release=fast
zig build test-cdt-super-triangle test-cdt-cap-seed test-cdt-row-growth test-cdt-vertex-insertion --release=fast
zig build test-cdt-cavity-discovery test-cdt-cavity --release=fast
```

On Windows, add `.exe` to executable paths. With no capture arguments, replay runs only synthetic contract checks. Use the capture platform and CPU target so floating-point results are comparable. Replay compares both implementations to each captured status and ordered triangle row. It reports peak used arena bytes and flip IDs and checks short-span recovery, not latency. The replay reserves 4 MiB and 4,096 flip IDs, plus guards. The `TryResolve` candidate omits overlap and original-edge metadata because raw caps do not classify layers, conform constraints, or diagnose forbidden intersections. Its one-shot cap path does not query a point locator; see [C99 cap surface audit](cdt-c99-surface.md). Candidate uses fixed output and returns explicit status for geometry decline and scratch or output shortage. It leaves output rows, size, and usage untouched on failure. Replay rejects ordinary C++ `new` or `new[]` in candidate calls, including decline and shortage. `successful_vendor_new` counts requests on successful pinned-oracle calls. These counts are not process memory. Production uses pinned CDT.

`cdt-cap-timing` preallocates equal output spans, reuses arena scratch, and checks status and ordered rows before and after six alternating ABBA/BAAB blocks per capture. Timed batches replay in capture order without file I/O, row comparisons, or allocation counters. `wall_ns` is elapsed time for the complete batch. TSV can be partial on failure; require exit code 0. These are warmed cap-only timings, not cold decomposition timings.

To isolate an arena change, stage the reference overlay with its own revision of the script. Compile the reference kernel with the same flags as `cap.o`, using that revision's source and local headers as well as its overlay. Rename the namespace and entry points:

```bash
-DCoacdCdtCapArena=CoacdCdtReferenceArena \
-Dcdt_arena_prepare=cdt_reference_prepare -Dcdt_arena_emit=cdt_reference_emit \
-Dcdt_arena_cap=cdt_reference_cap
```

Compile `cdt_cap_timing.cpp` with `-DCOACD_CDT_REFERENCE_ARENA`. Replace `src/deps_cdt.cpp` with `reference.o` on the link line and keep the candidate's `predicates.o`. If the reference uses C99 predicates, compile its kernel and predicate object with `-Dcdt_incircle_refine=cdt_reference_incircle_refine` and `-Dcdt_orient2d_refine=cdt_reference_orient2d_refine`, then link both. The `reference-arena` comparator reuses the same scratch and output spans as `arena`.

### Whole-solver CDT comparison

After staging the overlay as above:

```bash
zig build build-bench build-bench-cdt-arena test-cdt-arena-solver \
  -Dcdt-arena-overlay="$out/overlay" --release=fast --prefix "$out/clean"
python scripts/compare-cold-bench.py "$out/clean/bin/coacd-bench.exe" \
  "$out/clean/bin/coacd-bench-cdt-arena.exe" bench/pamo-corpus.json "$out/compare"
```

The second executable links an uninstalled solver archive with the arena adapter instead of pinned CDT. No normal build target uses it. The adapter retains a lazy 256 KiB slab per thread, retries scratch shortage in temporary backing, and grows caller output once after prepare. No vendor fallback. Overlay path is relative to the project root.

The Windows runner checks manifest OBJ hashes, exact ordered hull output and collision probes, then summarizes fresh-process ABBA/BAAB blocks. Add optional `hullSha256` to pin output to an earlier run. Cold solve wall time is separate from whole-process CPU, peak working set, and peak private commit. For allocation diagnostics, build **both** executables separately with `-Dcount-cold-new=true` and pass `--allocation-diagnostic` to the runner. Ordinary C++ requests and cumulative payload are not peaks. Do not time diagnostic runs.

## Experimental hull builders

```bash
zig build test-hull-backends -Dexperimental-hulls=true
zig build test -Dexperimental-hulls=true --release=fast
```

The flag fetches pinned upstream archives and links three adapters into the static library only. Default hull selection is unchanged by this flag. No installed header, shared library, or public API switch changes. The strict C99 test calls each adapter directly through [`src/deps.h`](../src/deps.h).

- **Box3D** `acf1467` (MIT): float hulls, collision thickness and topology caps. A successful budget-limited hull need not contain all input points. Builds the hull-related sources, not the simulation world.
- **`libqhull_r`** `v8.0.2` ([Qhull license](https://github.com/qhull/qhull/blob/v8.0.2/COPYING.txt)): double hulls, `Qt` triangulation, no `QJ` perturbation. Adapter declines zero-area facets. Qhull may print input diagnostics to stderr.
- **`convhull_3d`** `c41bf92` (MIT with BSD-2-Clause-derived code): selects a full-dimensional seed, then uses the upstream perturbation and emits original double vertices. Adapter declines collapsed triangles. Upstream does not safely report every allocation failure; keep this path experimental.

Box3D and `convhull_3d` do not guarantee recoverable vendor allocation failures. `DEPS_OUT_OF_MEMORY` covers failed caller output growth and caught adapter allocation failures. Keep upstream license notices when distributing experimental builds. See [source comparison](research/hull-backends/first-blush/answer-analyst.md) for details and limits.

```bash
zig build bench -Dexperimental-hulls=true --release=fast -- \
  --cold-only --repeat 1 --trial-hull qhull --final-hull baseline --hull-smoke
python scripts/probe-hull-matrix.py BENCH_EXE NEW_OUTPUT_DIR
```

Opt-in benchmark selectors take `baseline`, `box3d`, `qhull`, or `convhull`. `baseline` means QuickHull with local hull fallback in the trial slot, and the local hull in the final slot. The historical matrix used Bullet. A candidate can decline; discard its partial rows and use the original slot. `--hull-smoke` checks closed outward output and emits diagnostic TSV: `hull-smoke` reports attempts and declines; `hull-search` reports `Clip` calls, cut searches, and applied splits; `hull-work` reports calls, input points, and wall nanoseconds by adapter path. Adapter time includes packing and output extraction. Omit `--hull-smoke` for clean timings. The runner writes per-pair TSVs, logs, and JSON for all 16 pairs on the three built-in controls. See the [matrix report](../reports/hull-replacement-matrix.html).

### Export comparison hulls

With the experimental benchmark, add `--hull-obj-dir NEW_DIR` to a `--cold-only` run. Output uses one `o hull_N` object per hull with full-precision XYZ in input space. Export runs after timing. Valid geometry that fails the fit gate still exports and retains its failing grade and exit code. Existing directories are never overwritten.

For a contact sheet, run the same fixtures with `--trial-hull baseline` and `--final-hull baseline`, `box3d`, or `qhull`. Put OBJ directories `baseline/`, `box3d/`, `qhull/` and same-named TSV reports in one export root. Pass that root to Blender 4.5+:

```bash
blender -b --factory-startup --python-exit-code 1 \
  --python scripts/render-hull-comparison.py -- EXPORT_ROOT
```

To compare trial backends, fix `--final-hull` to `baseline` (Bullet) or `qhull`. Run `--trial-hull baseline`, `qhull`, and `convhull`; use those names for OBJ directories and TSVs. Add `--fixed-final bullet` or `--fixed-final qhull` after `EXPORT_ROOT` to label the grid.

Renderer verifies each OBJ against the report's ordered output hash. It saves `comparison.blend`, `comparison.png`, and `verified.json`. Rows use one shared frame per fixture; colors distinguish hulls within a result, not correspondence across variants.

## Cold line coverage

[Measured lines by dependency, per-file output and replay command](cold-line-coverage.md). Coverage counts distinct source lines hit by cold solves, not time spent.

## Cold timeline

[View the cold-solve timeline](cold-timeline.svg) for teapot body, repaired Voron, and repaired Menger. Phase bands use elapsed wall time from C++ `RunDecomposition` entry to exit. Each column under a band shows the work mix in that time window, not a sequence sorted by cost. The innermost timed scope owns each interval: `clip` excludes `triangulate` and cap `filter`; `other` includes all uninstrumented work. Each fixture has its own seconds axis.

Recreate with Python 3.9+ and the standard serial Zig build. `stage` copies source into a new directory and inserts trace scopes there. Use one mesh, one repeat, and cold-only mode per capture. Run from repository root:

```bash
root=$(pwd -W)  # Git Bash on Windows; use pwd on Unix
python scripts/cold-timeline.py stage build/cold-trace
(cd build/cold-trace && zig build bench --release=fast -- --cold-only --repeat 1 --no-controls \
  --mesh tea-pot "$root/build/bench-assets/tea-pot.obj" \
  --probe tea-pot mouth clear -.346 .15 .06 -.346 .055 .06 \
  --probe tea-pot bottom blocked -.346 -.02 .06 -.346 .035 .06) \
  > build/body-case.tsv 2> build/body.trace
python scripts/cold-timeline.py render --run 'Teapot body' build/body.trace > build/body.svg
```

Add `--run LABEL TRACE` for each extra panel. Use the corpus runner and frozen references to verify exact outputs. The serial recorder buffers up to 1,000,000 transitions; rendering rejects overflow or multiple solves. No file IO inside the trace interval. Trace export runs before the instrumented benchmark timer stops: **never use that binary for speed comparisons.**

## Quality gates

- **Exact:** compare full ordered serialized bytes in memory across repeats and cache modes. Include hull counts, vertex and triangle counts, IEEE-754 doubles, and triangle indices in little-endian order. No sorting or rounding. Across reports, compare SHA-256 of these bytes. Input hash covers ordered mesh and probe definitions; mismatched inputs cannot pass.
- **Equivalent:** changed bytes require the same configured caps and no increase in baseline hull count or total vertices. All required probes must pass. Compare RMS and p95 for both missed and excess surface. Allow at most the explicit per-fixture `--max-fit-delta ID FRACTION` above each reference value. Distances are normalized by the source AABB diagonal. Initial comparison uses `0` for each fixture: no measured regression. Positive tolerances require separate calibration. No probes or no tolerance means changed bytes are `ungraded`, not passed.
- **Fit:** 4,096 deterministic area-weighted samples per surface. Missed is source-surface distance to the hull union. Excess is exposed hull-surface distance to the source triangles, not excess volume. Probes test finite segments against the hull union. Startup controls check that a filled gap and a missing solid fail, and that a shrunken hull raises missed-surface error.
- **Report:** `case` fields are ID, input SHA-256, output SHA-256, hull count, total vertices, exposed sample count, missed RMS/p95, excess RMS/p95, ordered probe signature (`C` clear, `B` blocked), and grade. `--reference` reads `baseline` rows from a prior report. Keep `exact`, `equivalent`, `ungraded`, and failures separate when reporting performance.
