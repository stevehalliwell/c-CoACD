# CDT cap surface for a C99 port

Scope: one projected cap, one bulk vertex batch, ordered constraints in `TryResolve` mode. Keep projection, post-filtering, stitching, output growth, and scratch retention outside the kernel. Production still uses pinned CDT. Reference: verified arena solver at `1743a58`, plus ordered cap captures from the pinned solver.

## What to omit

- **No point locator.** Bulk insertion partitions point IDs, then inserts in FIFO order using each queued parent as its walk start. Constraint traversal starts from vertex-to-triangle adjacency; intersection repair inserts directly on a known triangle edge. Locator initialization and updates ran, but nearest-point results never fed this path. The benchmark overlay now replaces the locator with no-op maintenance and traps any nearest-point query. The stub keeps the generic CDT headers compilable; do not port it to C.
- **No general triangulation API.** Omit custom super geometry, later/randomized batches, as-provided insertion, conforming-edge refinement, depth peeling, polygon/domain classification, finalization, and renumbering. Scan raw triangle slots in order and skip super-triangle rows.
- **No generic constraint modes or metadata.** Keep `TryResolve`, fixed-edge membership, and cavity neighbors. Overlap counts and original-edge lists only serve other modes or finalization; the arena reference already omits them. Keep duplicate-edge and split semantics.
- **No unused predicates.** The cap needs double adaptive `orient2d` and `incircle`, including their relevant expansion paths. It does not use `orient3d`, `insphere`, or general float/template dispatch. Some omitted paths already compiled out; source reduction does not imply a speed gain.

## What must survive

- **Ordered insertion:** preserve the vendor [`portable_nth_element`](../3rd/cdt/CDT/include/portable_nth_element.hpp) partition and full tied-ID permutation, dimension tie choice, and FIFO child order. `qsort` or a different median partition changes the input to subsequent walks. Keep each triangle walk's local SplitMix sequence and restart behavior; it is not the solver's RNG.
- **Numeric behavior:** preserve super-triangle construction, tolerance `5e-17` multiplied by segment length, intersection interpolation order, and flip tests. `orient2d` magnitude matters to both tolerance and interpolation; matching only signs is insufficient. Keep expansion order, error bounds, and the reference target's explicit FMA/Dekker choice. Match compiler FP behavior; do not mix a predicate rewrite with a new contraction policy.
- **Topology and output:** keep vertex/triangle IDs, neighbors, left/right cavity order, existing triangle-slot reuse, LIFO flips and follow-up tasks, winding, and inserted intersection IDs. Output stays one-based and may reference intersection vertices beyond the original border. The clip caller still filters them.
- **Ownership and failure:** use fixed caller-owned arena/output spans, exact prepare/emit counts, immutable backing during emit, and explicit decline or resource status. Keep shortage retry and output growth in the adapter. Reuse the existing C99 arena, edge table, ring, and flip stack rather than port their C++ views.

## Port order and gates

1. Specialize the local C99 state to 2D double points and integer triangle/edge IDs. `probes/cdt_partition.h` retains the upstream ID permutation. `probes/cdt_bulk_order.h` preserves emitted `(vertex, parent)` pairs; the adapter borrows scratch and performs geometry insertion.
2. Port the two live predicate families behind a small internal C interface. `probes/cdt_incircle.{h,c}` now handles in-circle with the original adaptive stages and exact fallback. Port `orient2d` next. Compare same-target determinant bits and tolerance decisions on near-collinear, near-cocircular and intersection cases.
3. Port flip/topology and constraint cavity routines with the same processing order. Compile the kernel as strict `-std=c99 -pedantic-errors`; keep the solver adapter C++. Compare statuses and ordered rows against both pinned and the verified arena reference. Check no allocator or C++ runtime references. Repeat shortage/retry/guard, frozen whole-solver, and collision checks before proposing adoption.

Retain [CDT MPL-2.0](../3rd/cdt/LICENSE), [Lenthe predicate notices](../3rd/cdt/CDT/include/predicates.h), and [LLVM selection notices](../3rd/cdt/CDT/include/portable_nth_element.hpp). Document the pinned source for each ported block. Do not change the submodule.

## Checks at the locator cut

- 15,694 Windows and 1,557 same-platform Linux captured caps matched pinned status and ordered triples. 71 synthetic cases on both platforms, including 64 proper crossings in one cap, ran without a nearest-point query. Short scratch and retry still pass.
- Four Windows cold solver fixtures matched frozen ordered hulls. All eight collision probes passed. Default and arena adapter checks passed.
- Optimized Windows candidate object: 48,003 → 44,304 B of COFF code sections (7.7% less). Public frame peak used arena: 161,136 → 160,992 B, separate from flip scratch. These are not binary footprint, process memory, or timing claims. No cold retiming for the locator cut.
- Local evidence: `build/bench/cdt-arena/c99-audit/`.

## C99 ID partition checks

- `zig build test-cdt-partition` compares 284,579 complete permutations against pinned CDT, including every ternary tie pattern through nine IDs. Windows Debug and ReleaseFast passed; Linux passed with undefined-behavior checks. LLVM notices accompany the port.
- Exact same-platform replay: 15,694 Windows captures, 1,557 Linux captures, and 71 synthetic cases on each platform. Four Windows cold fixture hulls and eight probes passed. Used scratch unchanged.
- Against `ad75809`, final partition candidate cut optimized Windows COFF code from 44,304 to 43,007 B (2.9%). Cached pivot and scan-minimum coordinates reduce repeated loads in the source; warmed cap timing did not show a repeatable gain. Paired wall medians across three captures: +3.83%, −1.42%, +1.89%; three wins in six blocks each. No cold timing claim.
- Local evidence: `build/bench/cdt-arena/c99-partition/`.

## C99 bulk insertion scheduler checks

- `zig build test-cdt-bulk-order` matches 908,292 `(vertex, parent)` pairs across 2,112 traces against pinned CDT's scheduling and selection. Windows Debug and ReleaseFast plus Linux UBSan passed. Queue capacity matches the old formula across 1–65,536 and around larger powers of two. Short spans and guards passed.
- 15,694 Windows and 1,557 Linux captured caps plus 71 synthetic cases per platform still match. Four frozen Windows cold hulls and eight probes passed.
- On x86-64, each queue task shrinks from 56 to 48 B. Initial queue reservation saves 8 B per slot, up to 4,096 B on these captures; maximum total arena use stays unchanged. Optimized Windows COFF code 43,007 → 42,218 B (−1.8%). No `log2` or `pow` calls remain in the kernel IR.
- Against `ded56b8`, three warmed cap captures give paired medians +3.08%, −1.23%, −2.44% (2/6, 3/6, 4/6 wins). No repeatable gain or cold timing claim.
- Diagnostic batch timers put 91–93% of combined vertex and constraint time in vertex insertion on these captures. Nested timers point to Delaunay flip handling as the largest measured vertex subphase; timer overhead prevents a clean share estimate. Prioritize flip predicates and neighbor access over cavity tuning for these workloads. Rare repair paths still need correctness coverage.
- Local evidence: `build/bench/cdt-arena/c99-bulk-order/`.

## C99 in-circle predicate checks

- Inlined filter plus strict-C99 refinement. Preserve the determinant expression, error bounds, expansion grouping, stable merge ties, and explicit FMA/Dekker selection. Rare branches use bounded stack arrays, no allocator. `orient2d` and its C++ header remain in use. Retain Lenthe's notice in `probes/cdt_incircle.license.txt`.
- `zig build test-cdt-incircle` matches both C99 and C++ inline determinant bits against pinned CDT on 150,000 inputs. All four exit paths covered, including exact fallback. Windows Debug and ReleaseFast plus Linux UBSan with both Dekker and FMA passed.
- Exact replay: 15,694 Windows and 1,557 Linux captured caps, plus 71 synthetic cases per platform. Four frozen Windows cold fixture hulls, eight probes, and the arena adapter checks passed. Used arena and flip spans unchanged.
- Optimized Windows COFF code across both candidate objects: 42,218 → 31,639 B (−25.1%). C predicate IR has no allocator or C++ runtime reference.
- Warmed Windows cap batches against `d48928a`: 5.9–8.9% lower paired wall medians across three captures in two runs; won 32/36 paired blocks. Separate stage counts recorded 22.26M tests, over 98% ending in the inline filter. No exact fallback in those captures; synthetic tests cover it.
- Sixteen clean cold Windows processes across public frame and teapot matched frozen hulls and applicable probes. Median wall about 1% lower on both, with overlapping ranges; no repeatable cold solver gain established.
- Local evidence: `build/bench/cdt-arena/c99-incircle/`.
