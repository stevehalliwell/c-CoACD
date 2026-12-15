---
"id": "01a27ba8-7738-73d2-b5b8-4bd474fdb526"
"name": "convert-nanoflann-to-explicit-workspace"
"created_at": "2026-12-15T21:42:47.864Z"
"desc": "Compare nanoflann, a linear pair gate, PicoTree, and a caller-scratch KD tree without changing default scoring."
"tags": []
"status": "review"
"priority": 0
---
## Outcome

Build a reviewable scoring comparison. Keep nanoflann as production default and ordered-output oracle. Compare a linear 1-NN gate with nanoflann face scoring, PicoTree (MIT) for both paths, and a specialized C-style C++ 3D KD tree for both paths. Pause at review before adopting any change. Follow [workspace refactor](convert-dependencies-to-explicit-workspaces.md).

## Technical contract

- Test `deps_min_point_distance` and `deps_sampled_face_distance` in C through `src/deps.h`. Build a deterministic synthetic corpus of strided point rows, triangle rows, and associated surface samples. Cover empty source, target, and sample spans; duplicates and distance ties; fewer than 10 neighbors; small and large trees; alternating sizes; and the two-direction face score. Freeze baseline statuses and distance bits from the old implementation. Use known-answer controls too: empty source or sample side gives `DBL_MAX`; empty target with a nonempty source gives `sqrt(DBL_MAX)`.
- Use `c-tool-starter` at `7aae515` for generated `TEST` and `BENCH` runners. Copy only `base.h`, `test.h`, `bench.h`, and required notices. Integrate with CoACD's Zig build, not the starter build driver. Keep strict C99 `deps.h` compilation as a separate check; starter runners use native C99 with compiler extensions. Keep the small synthetic dataset in source; raw timing and baseline reports under `build/`.
- Run the corpus and benchmarks against unmodified scoring internals before switching. Time fresh workspace plus score separately from repeated scores with reused backing. Keep dataset generation and validation outside timed samples. Capture workspace allocation requests and peak backing separately from clean wall-time batches.
- Give every variant the same private score calls, corpus, ordered-neighbor probe, allocation meter, clean bench, and cold solver harness. Share face scoring code. Linear gate need not pick the same row ID for tied 1-NN results: solver consumes only the distance.
- Build the specialized KD tree with plain state structs, free functions, and caller-supplied scratch. Keep both trees and input borrows alive across both face passes. Publish only the scalar to caller storage. Verify exact-capacity scratch, alignment, `DEPS_OUT_OF_MEMORY`, no heap fallback, and reuse after failure. PicoTree's library-owned scratch is a comparison result, not an exception for production adoption.
- Require exact neighbor order and squared distance bits in any full replacement, plus exact score bits and ordered hull bytes. Keep measured incompatibilities visible; do not adjust the oracle to fit candidates. Preserve public API, default behavior, optional configurations, and vendor notices. SI ingress is separate.

## Plan

1. Freeze score bits with unmodified nanoflann. Add score tests, direct 1-NN/10-NN probes, and fresh/reused timing and allocation cases.
2. Isolate three candidates in experimental builds. Port the ordered tree to caller-owned scratch. Pin PicoTree and retain vendor notices.
3. Replay compatibility and interleaved performance checks. Compare source and object footprint, timing spread, scratch ownership, and allocation requests. Present results before deciding what to adopt.

## Acceptance

- Compare all four variants against the same tests and workloads. Record which fail ordered results, scoring, or solver output. Separate nearest distance, row identity, and the solver-visible score.
- Specialized KD tree passes two live trees, independent workspaces, fixed scratch, no fallback, and reuse after failure.
- Default Debug and ReleaseFast CoACD checks, including static/shared and CLI builds, remain intact. Record measured differences and limits; no adoption in this task.

## Verification

- Historical comparison only. Binaries, comparison tools, report, and raw evidence moved to the sibling `CoACD-retired-score-evidence` archive with relative paths preserved. See [adoption](adopt-linear-gate-and-kd3.md) for the current build.
- Debug and ReleaseFast: nanoflann, linear gate, and KD3 pass all five score tests. KD3 matches all 1,196 ordered neighbor results and squared-distance bits. Linear changes 111 tied 1-NN IDs but no squared-distance bits. PicoTree passes brute-force distance checks within tolerance but fails the tenth-neighbor score tie. Its output bits also differ on the random cloud.
- KD3 passed exact scratch capacity, misalignment, exhaustion, two live trees, no hidden allocation, growth failure, and reuse. Its fixed depth and index bounds are not cleared for production adoption.
- Four serial rounds on five cold fixtures: 80 ordered hull hashes match frozen references, 128 probes pass. Windows static/shared checks, Debug/ReleaseFast install, experimental hull tests, and a byte-identical tetrahedron CLI smoke pass. Menger, private cases, and non-Windows builds were not replayed.
- KD3 face-score peak requested payload: 143,936 B fresh / 143,952 B reused versus 292,640 B / 227,144 B. Standalone COFF code with the query probe: 8,307 B versus 15,419 B. All face-score timing ranges overlap. No cold speedup established for an exact replacement.
- Pair-gate follow-up: captured 16,915 calls on repaired Menger, teapot body/lid, and repaired Voron. All four instrumented ordered hull hashes match frozen references. Call-weighted median smaller/larger side: 45/67 vertices. Larger-side p95: 105; 22 calls exceed 256; maximum 409. Menger accounts for 15,855 calls. Replay 114 real pairs with exact gate bits: linear wins 11 of 12 groups in all six rounds, and wins the largest group in four of six. Synthetic equal 4,096×4,096: nanoflann wins 6/6 (median paired ratio 2.30×); similarly sized large real pairs were not observed. No cold-solver speed claim. Evidence: `build/bench/nanoflann/gate-scale/replay/summary.json`.
