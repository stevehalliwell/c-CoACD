# Native CoACD benchmark

Run from repository root with Zig 0.17. `zig build bench --release=fast` runs cube, L-prism, and torus controls. No downloads or Workbench process required. See [first results](results.md) for cache reuse, hot spots, and build comparisons.

## Public fixtures

[Poly Haven `tea_set_01`](https://polyhaven.com/a/tea_set_01), [CC0](https://polyhaven.com/license). Optional Node 22+ stages the meshes. The [staging script](../scripts/stage-bench-assets.mjs) pins source URLs, glTF/geometry buffer SHA-256, and output OBJ SHA-256. It extracts the teapot body (node 5; 4,214 vertices, 8,432 triangles) and lid (node 9; 1,858 vertices, 3,712 triangles) separately. It applies node translation and welds exact position matches in triangle traversal order. No geometric repair, rounding, or triangle reordering.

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
)
zig build bench --release=fast -- --repeat 3 "${corpus[@]}" > build/bench/fast-native.tsv
zig build bench --release=fast -Dcpu=baseline -- --repeat 3 "${corpus[@]}" \
  --reference build/bench/fast-native.tsv \
  --max-fit-delta cube 0 --max-fit-delta l-prism 0 --max-fit-delta torus 0 \
  --max-fit-delta tea-pot 0 --max-fit-delta tea-lid 0 > build/bench/fast-baseline.tsv
```

`--mesh ID FILE.obj` accepts geometry-only OBJ (`v`, triangular `f` with positive vertex indices, comments). Manifold check runs before timing. Do not repair in place: give a repaired derivative its own ID, recipe, and hash. Suzanne has open edges after exact weld. The combined teapot body/lid fails the manifold check; only separate nodes qualified. Athena is not staged or measured.

## Timing and cache scope

Fixed seed `0`. Threshold `0.12`; hull cap `8`; vertex cap `32` per hull; sampling resolution `1000`; MCTS nodes/iterations/depth `10/60/2`. Merge and decimation on; PCA, extrusion, real metric, and external preprocessing off. Automatic cut axes. `--repeat` accepts `1..10` (default `3`). Run variants serially on the same machine with the same arguments. Keep raw samples and inspect run-to-run variation before attributing small differences to a build flag.

- `cold`: normal C++ API call with no prepared mesh or cut cache. Includes in-call normalization and manifold check.
- `prepare`: standalone `PrepareMesh` call. `prepared`: solver call with prepared input, no scored cuts.
- `cut-fresh`: prepared input with empty scored-cut cache at target threshold. `cut-fill`: independent cache filled at `0.08`. `cut-warm`: reuse those scored cuts at `0.12`. Compare `cut-fresh` and `cut-warm` to isolate reuse; include `cut-fill` when estimating cost from an empty cache.
- `sample` rows carry total wall time in ms. Cache-enabled calls also report partition and finalization in whole ms, new cut searches, and reused cut decisions (not score-only hits). `median` rows summarize per-mode samples. Mesh IO, serializing/hash checks, probes, and fit evaluation stay outside timers.
- `range` tests one different setting inside the reported range against a fresh cold run. It is a check, not an exhaustive range proof. No finalized-output lookup is timed as decomposition.
- `build` gives Zig version, optimize mode, and effective CPU model. `error` rows and non-passing `case` rows are not evidence of speedups. Do not use timings from a case that aborts before grading.

## Quality gates

- **Exact:** compare full ordered serialized bytes in memory across repeats and cache modes. Include hull counts, vertex and triangle counts, IEEE-754 doubles, and triangle indices in little-endian order. No sorting or rounding. Across reports, compare SHA-256 of these bytes. Input hash covers ordered mesh and probe definitions; mismatched inputs cannot pass.
- **Equivalent:** changed bytes require the same configured caps and no increase in baseline hull count or total vertices. All required probes must pass. Compare RMS and p95 for both missed and excess surface. Allow at most the explicit per-fixture `--max-fit-delta ID FRACTION` above each reference value. Distances are normalized by the source AABB diagonal. Initial comparison uses `0` for each fixture: no measured regression. Positive tolerances require separate calibration. No probes or no tolerance means changed bytes are `ungraded`, not passed.
- **Fit:** 4,096 deterministic area-weighted samples per surface. Missed is source-surface distance to the hull union. Excess is exposed hull-surface distance to the source triangles, not excess volume. Probes test finite segments against the hull union. Startup controls check that a filled gap and a missing solid fail, and that a shrunken hull raises missed-surface error.
- **Report:** `case` fields are ID, input SHA-256, output SHA-256, hull count, total vertices, exposed sample count, missed RMS/p95, excess RMS/p95, ordered probe signature (`C` clear, `B` blocked), and grade. `--reference` reads `baseline` rows from a prior report. Keep `exact`, `equivalent`, `ungraded`, and failures separate when reporting performance.
