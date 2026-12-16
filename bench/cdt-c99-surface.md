# C99 CDT cap

Static and shared builds use the local strict-C99 cap in `src/cdt/`. Scope: one projected cap, one bulk vertex batch, ordered constraints in `TryResolve` mode. Projection, post-filtering, stitching, output growth, and scratch retention stay outside the kernel. Pinned CDT is an external test oracle only. Earlier checkpoints and measurements below use their original source paths and build targets.

## What to omit

- **No point locator.** Bulk insertion partitions point IDs, then inserts in FIFO order using each queued parent as its walk start. Constraint traversal starts from vertex-to-triangle adjacency; intersection repair inserts directly on a known triangle edge. Pinned locator initialization and updates ran, but nearest-point results never fed this path. The C99 cap has no locator.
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
2. `probes/cdt_predicates.{h,c}` ports both live predicate families with the original adaptive stages and exact fallbacks. Tests compare determinant bits and tolerance decisions; full replay checks ordered intersection repair. The candidate no longer includes vendor `predicates.h`.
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

- At `8f35786`, inlined in-circle filter plus strict-C99 refinement. Preserve the determinant expression, error bounds, expansion grouping, stable merge ties, and explicit FMA/Dekker selection. Rare branches use bounded stack arrays, no allocator. Retain Lenthe's notice in `probes/cdt_predicates.license.txt`.
- In-circle tests match both C99 and C++ inline determinant bits against pinned CDT on 150,000 inputs. All four exit paths covered, including exact fallback. Windows Debug and ReleaseFast plus Linux UBSan with both Dekker and FMA passed.
- Exact replay: 15,694 Windows and 1,557 Linux captured caps, plus 71 synthetic cases per platform. Four frozen Windows cold fixture hulls, eight probes, and the arena adapter checks passed. Used arena and flip spans unchanged.
- Optimized Windows COFF code across both candidate objects: 42,218 → 31,639 B (−25.1%). C predicate IR has no allocator or C++ runtime reference.
- Warmed Windows cap batches against `d48928a`: 5.9–8.9% lower paired wall medians across three captures in two runs; won 32/36 paired blocks. Separate stage counts recorded 22.26M tests, over 98% ending in the inline filter. No exact fallback in those captures; synthetic tests cover it.
- Sixteen clean cold Windows processes across public frame and teapot matched frozen hulls and applicable probes. Median wall about 1% lower on both, with overlapping ranges; no repeatable cold solver gain established.
- Local evidence: `build/bench/cdt-arena/c99-incircle/`.

## C99 orientation predicate checks

- `zig build test-cdt-predicates` matches orientation determinant bits on 150,006 inputs, including tolerance boundaries and all four exits. Both predicates pass on Windows Debug and ReleaseFast, and under Linux UBSan with Dekker and FMA. `orient2d` shares expansion helpers with `incircle`. Both refinements use bounded stack arrays, no heap.
- Preserve the original filter comparisons and return values. Test the error bound before the sign/zero exits; on a miss, retain the original sign and zero checks. In a separate head-to-head with the C99 sign-first order, bound-first won 14/18 paired blocks, with 7.4–9.8% lower paired medians on these captures.
- 15,694 Windows and 1,557 Linux captured caps plus 71 synthetic cases per platform matched. Four frozen Windows hull cases, eight probes and arena/default tests passed. Used arena and flip spans unchanged. Optimized Windows COFF code 31,639 → 31,820 B (+0.6%). No vendor predicate header in the candidate's include trace.
- Warmed Windows cap batches vs `8f35786`: 5.0–11.6% lower paired medians across two runs/three captures; won 33/36 paired blocks. Diagnostic counts: over 99.6% of orientation calls exited the fast filter in each capture. Real captures did not take the exact orientation fallback; adversarial determinant tests do.
- Sixteen clean cold Windows processes across public frame and teapot matched frozen hulls and applicable probes. Median wall −4.2%/−2.4%, whole-process CPU −4.7%/−5.6%. Both paired wall blocks favor the port on each mesh; raw ranges overlap. Evidence is limited to two meshes on this machine.
- Separate flip counts: about 32% of non-boundary flip candidates changed topology across these captures. Inspect generated code and consider deferring neighbor loads used only when a flip is accepted. No timing from the counted run.
- Local evidence: `build/bench/cdt-arena/c99-orientation/`.

## Cap-only topology and flip phases

- Staged `Triangulation` now exposes only one bulk insertion and one `TryResolve` constraint batch. It has no locator, custom super geometry, later/randomized insertion, conformance, layer peeling, finalization, external flip overload, or linear point-location path. Keep the walk's local SplitMix sequence. `CDTUtils` still carries generic helper source.
- Staged CDT headers 3,393 → 1,996 lines, down 41% from `11b23c0` and 64% from pinned headers. Optimized Windows kernel code 31,820 → 32,218 B (+1.3%). Header counts include comments and declarations, not only live code.
- Pruning alone showed no consistent warm gain. Deferred mutation-only neighbor reads were exact but slower on two captures versus pruning alone; dropped. Keep separate initial and repair flip loops. The initial batch has no fixed edges, and the loop only flips around real or split vertices. Repair retains the fixed-edge lookup before the geometry test.
- 17,251 captured caps and 71 synthetic cases per platform matched on Windows and Linux. Debug Windows public capture and synthetics passed. Four frozen hulls, eight probes, and Windows ReleaseFast build/test 52/52 passed. Arena and flip peaks unchanged.
- Against `11b23c0`, two warmed runs give 3.0–5.6% lower paired medians across three Windows captures (26/36 paired wins). Against pruning alone, medians 1.5–5.1% lower (14/18 wins). Sixteen cold Windows runs across public frame and teapot stayed exact. Wall medians +1.4%/−0.2%; CPU medians −2.6%/−5.5%. Peak working set and private commit median differences below 1%. No cold wall-time gain established.
- Local evidence: `build/bench/cdt-arena/cap-topology-specialization/`.

## C99 triangle walk

- Borrow points and triangle rows without allocation. Verify C++ member types, sizes and offsets. Keep the pinned per-walk SplitMix offsets and first matching neighbor. Classify the final triangle from its three already-computed determinants instead of evaluating them again. Remove the unused staged C++ walk, RNG, and point-in-triangle helpers.
- Staged CDT headers 1,996 → 1,950 lines; 85 new C99 lines. Windows optimized kernel code 32,218 → 31,453 B (−2.4%). Arena and flip peaks unchanged.
- 100,000 ordered grid hits matched the pinned walk in Windows Debug/ReleaseFast and Linux. 17,251 captured caps and 71 synthetics per platform stayed exact. Windows ReleaseFast build/test 55/55; sixteen Windows fresh processes passed frozen hull and probe checks.
- Warm vs `43cd373`: five of six capture medians 3.8–7.0% lower; one +0.3% (26/36 paired wins). Cold public frame/teapot wall medians +4.4%/−11.8%, CPU −1.0%/−0.7%. Teapot wall delta varied by block (−9.6%/−2.8%). No general cold gain. Peak working set and private commit medians within 0.7%.
- Local evidence: `build/bench/cdt-arena/c99-walk/`.

## C99 triangle writes

- Flip, interior split, and shared-edge split write borrowed rows in C99. Preserve redirects, vertex adjacency and stack order. C++ still allocates the two new IDs before each split and propagates shortages. Remove the unused arena row `erase` and staged C++ neighbor-by-ID redirect.
- Staged CDT headers 1,950 → 1,926 lines. New triangle-row header 128 lines; the walk shares its row reader. Optimized Windows kernel code 31,453 → 31,424 B. Replay scratch and flip peaks unchanged.
- 300 direct mutation cases pass on Windows Debug/ReleaseFast and Linux. Exact 17,251 real caps and 71 synthetics per platform. Windows ReleaseFast build/test 58/58; sixteen fresh processes match frozen hulls and probes.
- Warm vs `feb7aa6`: paired medians −0.6% to +3.5% (15/36 wins); no repeatable gain. Cold public frame/teapot wall +0.8%/−1.3%, CPU +2.0%/+2.8%; peak working set and private commit medians within 0.4%. Small cold sample does not establish a regression or gain.
- Local evidence: `build/bench/cdt-arena/c99-triangle-writes/`.

## C99 flip loop

- Initial insertion and crossing repair now call the C99 flip loop. Keep explicit ordered slot branches, the original determinant arguments (query last for `cdt_incircle`), and fixed-edge lookup before the geometric check. Bulk passes no fixed-edge table. Remove staged C++ slot discovery, geometry decision, and flip write wrapper.
- Staged CDT headers 1,926 → 1,660 lines. New flip header 92 C99 lines. Optimized Windows kernel code 31,424 → 31,819 B (+1.3%). Arena and flip peaks unchanged.
- 35 direct strict-C99 cases pass on Windows Debug/ReleaseFast and Linux. Exact 17,251 captured caps and 71 synthetics per platform. Windows ReleaseFast build/test 60/60; sixteen fresh cold processes pass frozen hull and probe gates.
- Indexed slot variant was exact after correcting the in-circle argument rotation, but five of six warm medians regressed 6.1–10.4%. Drop it. Explicit branches won 26/36 paired blocks vs `7e4b575`; five medians 3.0–8.4% lower, one +2.8%. Cold frame/teapot wall +2.9%/+3.3% and CPU +2.1%/−1.3%; wall batch ranges overlap and teapot block direction differs. No general cold gain. Peak working set and private commit medians within 0.2%.
- Local evidence: `build/bench/cdt-arena/c99-flips/`.

## Four-slice comparison against `11b23c0`

- At `27179a5`, staged CDT headers 3,393 → 1,660 lines (−51.1%). Optimized Windows kernel code 31,820 → 31,819 B. Neither measure is shipped binary size. Default solver still uses pinned CDT.
- Warm cap paired medians 5.5–13.2% lower across two orders of three Windows captures (31/36 wins). Capture replay peak used arena unchanged: 167,360 B Windows; 160,992 B Linux. Flip peak 65/64 IDs. Replay reserves 4 MiB and 4,096 IDs; these are not solver retention figures.
- Sixteen clean cold processes on Windows matched frozen hulls and probes. Frame/teapot wall medians −1.4%/+0.7%; CPU +4.0%/+4.8%. No end-to-end improvement; flag CPU for confirmation before adoption. Peak working set and private commit medians within 0.1%.
- Remaining live C++: arena row growth and orchestration, super-triangle setup, edge traversal and constraint splitting, cavity retriangulation, and remaining adjacency helpers. Use `27179a5` and pinned CDT as separate oracles.
- Local evidence: `build/bench/cdt-arena/c99-flips/session-comparison/`.

## C99 constraint fan

- C99 now finds existing edges and first crossed triangles and pivots endpoint adjacency. Existing-edge lookup returns only a boolean, so check both edges of the initial triangle before walking clockwise. The crossed-triangle search retains pinned determinant magnitudes, left-first ties, and decline behavior. Drop the staged pair/tuple, generic hash and collection helpers, and unused triangle utilities.
- Instrumented replay across three Windows captures found an existing edge in over 99.5% of checks. The new initial-row shortcut matched about 23% of checks that would otherwise take the long way around the fan. Caching a determinant in the rare crossed-triangle path showed no consistent warm benefit; dropped. Avoid indexed slots in the ordinary existing-edge walk: that variant was 1.8–3.0% slower than the checkpoint.
- Staged CDT headers 1,660 → 1,288 lines (−22.4%); add 107 C99 lines. Optimized Windows kernel code 31,819 → 31,774 B. Unchanged scratch peaks (167,360 B Windows, 160,992 B Linux) and flip peaks (65/64 IDs).
- 161,376 ordered fan queries, 240 edge checks and 24 pivots match pinned CDT on Windows and Linux, including exact and one-ULP-below tolerance ties. Exact replay for 17,251 captured caps and 71 synthetics per platform. Windows ReleaseFast build/test 61/61; sixteen fresh cold processes match frozen hulls and probes.
- Warm vs `27179a5`: five of six medians 1.3–3.1% lower; one +0.2% (28/36 paired wins). Shortcut alone: 1.3–3.0% lower (31/36 wins). Cold frame/teapot wall −4.0%/+0.7%, CPU flat/+1.6%. Both frame wall blocks improved; no general cold gain. Peak working set and private commit within 0.3%.
- Local evidence: `build/bench/cdt-arena/c99-constraint-fan/`.

## C99 constraint edges

- Store sorted `cdt_edge_pair` values in the constraint stack and call the C99 fixed/outer tables directly. Keep endpoint and split order, key bits, and assign vs insert behavior. Reuse the returned value slot when a duplicate cavity edge marks a hanging boundary. Delete staged `Edge` and the 28-line C++ table adapter.
- Staged CDT headers 1,288 → 1,253 lines. Optimized Windows kernel code 31,774 → 31,403 B (−1.2%). Replay arena and flip peaks unchanged.
- 40,000 strict-C99 table operations, canonical limit keys, duplicate/assign and shortage checks passed on Windows Debug/Fast and Linux. Exact 17,251 captures and 71 synthetics per platform. Windows build/test 59/59; sixteen cold processes match frozen hulls and probes.
- Warm vs `4fdcc4d`: two capture orders plus a confirmation, 30/54 wins, paired medians −2.2% to +8.9%. Public frame medians +0.6%, +8.9%, +3.8%; no warm gain from the port. Cold frame/teapot wall +2.6%/−1.2%, CPU +1.0%/−0.3%. Peak working set and private commit within 0.4%. Keep this benchmark-only; revisit frame cost before adoption.
- Local evidence: `build/bench/cdt-arena/c99-constraint-edges/`.

## C99 cavity fill

- Retriangulate both cavity sides in C99. Keep arena stack growth, triangle reuse, later-child-first pushes, Delaunay determinant order (including the first self-test), and boundary/parent write order. Remove staged task, Delaunay selector, and adjacency-write methods.
- Staged CDT headers 1,253 → 1,040 lines (−17%). Add 122 C99 fill lines and share C99 edge slot lookup with constraint discovery. Optimized Windows kernel code 31,403 → 31,656 B. Sharing the two child branches and borrowing the outer table removed 695 B versus the first C99 variant. Used arena and flip peaks unchanged.
- Direct C99 tests pass ordered splits, all external edge slots, cocircular ties, missing boundaries, and task shortage. 17,251 captures and 71 synthetics per platform exact on Windows and Linux. Windows ReleaseFast build/test 63/63; sixteen fresh processes pass frozen hulls and probes.
- Warm vs `a686b8c`: paired medians −7.0% to +8.9% (18/36 wins), no repeatable gain. Cold frame/teapot wall +0.7%/+0.6%, CPU +2.8%/−0.5%. Working set and private commit medians within 0.1%. No cold gain established.
- Local evidence: `build/bench/cdt-arena/c99-cavity-fill/`.

## C99 crossing geometry

- Port constraint tolerance, line-side classification, and crossing interpolation. Keep shorter projection per axis, second-segment ties, determinant magnitude and interpolation grouping. Evaluate two determinants instead of four when both axes choose the same segment. Remove staged generic geometry and dead cavity stager rewrites.
- Staged CDT headers 1,040 → 918 lines; add 63 C99 lines. Optimized Windows kernel code 31,656 → 31,936 B. Arena and flip peaks unchanged.
- 120,000 proper crossings match coordinate and tolerance bits and side classification. 80,255 same-segment cases skip two determinants; 39,745 mixed cases evaluate all four. Include side limits at one ULP and near-parallel lines. Windows Debug/ReleaseFast and Linux Dekker/FMA pass. 17,251 captures and 71 synthetics per platform exact, including synthetic intersection repair. Windows ReleaseFast 65/65; sixteen fresh cold processes pass frozen hulls and probes.
- Warm vs `d20554d`: paired medians −0.7% to +1.6% (15/36 wins). Real cap captures have no inserted crossing vertices; these batches do not measure the skipped determinants. Cold frame/teapot wall −0.8%/+0.9%, CPU −0.5%/+0.5%, working set and private commit medians within 0.1%. No general speedup.
- Local evidence: `build/bench/cdt-arena/c99-crossing-geometry/`.

## C99 cavity discovery

- Walk immutable point and triangle spans. Retain ordered triangle IDs, left/right chains, hanging-edge marks, fixed-edge precedence and the first on-line endpoint. Return a fixed crossing before topology changes; the caller still repairs, pivots and retriangulates in the same order.
- Staged CDT headers 918 → 742 lines; add 146 C99 lines. Seed each two-ID chain after one checked reserve instead of two checked appends. This retains arena growth order and reduces optimized Windows kernel code: 31,936 B baseline, 32,557 B with checked appends, 31,570 B with direct seeds. Benchmark executable remains 1,595,904 B.
- Windows Debug/ReleaseFast and Linux pass 729 rotated walks with reuse and 1,168 short spans. Cover complete cavity with a hanging boundary, on-line truncation, and first fixed crossing taking precedence. All 17,251 captures and 71 synthetics per platform exact; arena and flip peaks unchanged. Windows ReleaseFast 67/67. Sixteen fresh cold processes pass frozen hulls and probes.
- Warm vs `9c81485`: −1.6% to +1.5% paired medians, 25/36 wins. Cold frame/teapot wall −0.3%/+0.4%, CPU −0.5%/+0.5%; process peaks within 0.1%. No repeatable latency gain.
- Local evidence: `build/bench/cdt-arena/c99-cavity-discovery/`.

## C99 bounds and super-triangle

- Collect bounds in the finite-input validation pass, retaining the latest equal coordinate including signed zero. Reuse the box for super-triangle vertices and the bulk scheduler. Preserve seed IDs, arithmetic grouping, radius floor, recovery loop and scratch allocation order. Remove staged `Box2d`, its extra scan and the generic vertex input path.
- 50,009 bit-exact boxes and seed triples against pinned CDT, including 1,470 radius corrections. Six non-finite cases rejected before publishing bounds. Windows Debug/ReleaseFast and Linux `core2`/`znver4` pass. All 17,251 captured caps and 71 synthetics per platform exact; scratch and flip peaks unchanged. Windows ReleaseFast 69/69. Sixteen fresh cold processes match frozen hulls and collision probes.
- Staged headers 742 → 656 lines; add 47 C99 lines. Optimized Windows kernel code 31,570 → 31,672 B. Benchmark executable remains 1,595,904 B.
- Warm vs `dcce927`: effectively flat (−0.04% to +0.54% paired medians, 15/36 wins). Cold frame/teapot wall +0.1%/+0.2%, CPU −1.0%/+1.4%. Working set and private commit medians within 0.5%. One fewer scan, no measured latency gain.
- Inherited limit: finite inputs can overflow the center sum. If `cy` becomes negative infinity, the radius loop can fail to terminate. This port does not change extreme-range policy. Resolve before considering adoption.
- Local evidence: `build/bench/cdt-arena/c99-super-triangle/`.

## C99 initial rows

- Preserve cap reserve order and the 1.1× capacity rule from 1,000 input points. Seed the reserved triangle and adjacency rows, then publish counts for FIFO insertion. Copy input XY in bulk after the three super-triangle vertices. Use `deps_xy` for the staged point span; drop staged `V2d` and checked appends during initial load. Split-vertex growth is unchanged.
- Six seed span checks and 65,662 capacity checks pass on Windows Debug/ReleaseFast and Linux. All 17,251 captured caps and 71 synthetics per platform exact, with unchanged arena and flip peaks. Windows ReleaseFast 71/71. Sixteen fresh Windows processes match frozen hulls and probes.
- Staged headers 656 → 602 lines; add 41 C99 lines. Optimized Windows kernel code 31,672 → 31,314 B; benchmark executable 1,595,904 → 1,595,392 B.
- Timing vs `598de5e` is inconclusive. Warm paired medians −5.7% to +8.4% (23/36 wins). Cold frame/teapot wall −3.2%/+3.7%, CPU +8.2%/+7.5%, process peaks within 0.6%. Concurrent host work drove both baselines to roughly twice their previous cold wall times. Retest on an idle host before interpreting latency deltas.
- Local evidence: `build/bench/cdt-arena/c99-initial-rows/`.

## C99 arena row growth

- Replace the staged C++ row container with C99 spans. Preserve initial reserve order, doubling, alignment, live copies, ID limits, and constraint LIFO order. Claim two available triangle slots without the two 24 B placeholder writes. The split writes both before any read. Slow growth initializes the first row before a possible second reserve and retains shortage behavior.
- Use `cdt_triangle_row` for staged topology and prepared output. Remove generated `CDTUtils.h` and `CDTUtils.hpp`; no vendor utility types remain in candidate rows. Staged headers 602 → 367 lines. Optimized Windows kernel code 31,314 → 29,802 B; benchmark executable 1,595,392 → 1,593,856 B.
- Eight direct growth, alignment, shortage and reuse cases pass on Windows Debug/ReleaseFast and Linux. All 17,251 captures and 71 synthetics per platform exact, with unchanged arena and flip peaks. Windows ReleaseFast 73/73. Sixteen fresh Windows processes match frozen hulls and probes.
- Contended host vs `495dac3`: warm paired medians −1.2% to −5.8%, 27/36 wins. Cold frame/teapot wall −1.8%/+3.9%, CPU −2.9%/−0.6%, process peaks within 1.2%. No clean latency claim. Retest this and the initial-row checkpoint without concurrent host work.
- Local evidence: `build/bench/cdt-arena/c99-row-growth/`.

## C99 vertex insertion and fixed-edge repair

- Port the FIFO bulk driver, initial walk/split/flip, and fixed crossing repair. Preserve starts, triangle IDs, LIFO flips, guarded rewind and statuses. Initial flips skip the fixed table. Repair keeps it live through flips, then erases the crossed edge and inserts halves in order. Publish the split ID only on success.
- Staging script 511 → 184 lines. Generated headers 367 → 156 lines in one header; add 108 C99 lines. Optimized Windows kernel code 29,802 → 29,747 B; benchmark executable 1,593,856 → 1,593,344 B. Staged constraint scheduling remains.
- Eight direct cases pass on Windows Debug/ReleaseFast and Linux, including both insertion paths, short flip/table spans and rewind with or without growth. All 17,251 captured caps and 71 synthetics per platform exact; arena and flip peaks unchanged. Windows ReleaseFast 75/75. Sixteen fresh Windows processes match frozen hulls and probes.
- Contended host vs `a3491a7`: warm paired medians −1.3% to −2.9%, 28/36 wins. Cold frame/teapot wall +2.7%/−0.5%, CPU −3.1%/−1.3%, process peaks within 0.6%. Cold blocks disagree on wall direction. No clean latency claim.
- Local evidence: `build/bench/cdt-arena/c99-vertex-insertion/`.

## Standalone C99 cap kernel

- Port the ordered constraint loop and prepare/emit to `probes/cdt_cap_arena.c`. Remove the 156-line generated header, staging script and `-Dcdt-arena-overlay`. Keep the benchmark adapter and default solver unchanged. C99 alignment check matches C++ `max_align_t` on tested Windows and Linux targets. Ordered finite range checks avoid the Windows C runtime classifier.
- `test-cdt-cap-arena` links with libc, not C++. It verifies pinned ordered rows for a fixed crossing, alignment rejection, exact scratch retry, prefix and guard preservation, and one-shot emit. Optimized Windows kernel IR has only the two predicate refinements as non-intrinsic declarations; no allocator, exception or C++ runtime references. Linux standalone test links libc only.
- All 17,251 captured caps and 71 synthetics per platform exact, with unchanged arena and flip peaks. Windows ReleaseFast 77/77. Sixteen fresh cold Windows processes match frozen hulls and probes. Optimized kernel code 29,747 → 30,044 B; benchmark executable 1,593,344 → 1,593,856 B.
- Contended host vs `e297720`: warm paired medians −6.7% to +1.4%, 21/36 wins. Cold frame/teapot wall +6.8%/+0.6%, CPU −3.3%/+1.0%, process peaks within 0.5%. Both frame wall blocks were slower. Retest on an idle host before adoption; no clean latency claim.
- Separate exact allocation diagnostics vs pinned: frame 1,450,863 → 26,189 ordinary `new` requests and 2,457,267,872 → 477,782,804 cumulative B. Teapot 1,639,357 → 65,081 requests and 2,306,759,980 → 237,540,920 cumulative B. Counts cover the whole benchmark solver; these are not timing or peak-memory results.
- Local evidence: `build/bench/cdt-arena/c99-cap-kernel/`.

## Low-contention cold retest

- Windows Zig 0.17.0 ReleaseFast, `znver4`. Same public frame and teapot as above. Four ABBA/BAAB blocks per case for each final-kernel comparison, three for each earlier checkpoint. All 136 fresh processes matched frozen ordered hulls, quality reports, and applicable collision probes. Host CPU samples before and after showed no sustained background load.
- Final C99 vs pinned production: frame/teapot cold wall −8.4%/−7.2% and process CPU −7.6%/−7.1%. All eight wall blocks favored C99. Peak working set +1.4%/−1.3%; peak private commit +0.7%/+0.1%. Clean benchmark executable 1,638,400 → 1,593,856 B.
- Final C99 vs last staged (`e297720`): frame/teapot cold wall +1.8%/+0.9%, CPU +1.4%/+0.9%. Three of four wall blocks slowed on each mesh. Peak process memory differences within 0.3%. Warm medians across three captures in both orders −0.9% to +0.3%, 24/36 wins. The earlier +6.8% frame wall delta did not repeat; a smaller cold slowdown remained.
- Earlier cold retests, frame/teapot wall and CPU: initial rows vs `598de5e` +0.4%/+0.1% wall, flat CPU; row growth vs `495dac3` +0.1%/−0.5% wall, −1.0%/−0.5% CPU; vertex insertion vs `a3491a7` −1.0%/−0.3% wall, −0.5%/−0.5% CPU. No earlier multi-percent cold change repeated.
- Evidence: `build/bench/cdt-arena/c99-cap-kernel/quiet.ka9otpJs/`. Results cover two meshes on one host, before production adoption.

## Production adoption

- Use the same local cap in static and shared builds. Remove the CDT submodule and duplicate benchmark solver. Keep pinned differential tests opt-in with external headers. Install MPL-2.0, LLVM partition, and Lenthe predicate notices.
- Deliberate change: return `DEPS_ERROR` before reserving scratch when finite inputs produce a nonfinite super-triangle. In particular, an infinite center no longer stalls radius correction. Keep the original arithmetic for representable seeds. This is not a guarantee of predicate accuracy at arbitrary double ranges.
- Windows Debug 60/60, ReleaseFast plus install 78/78, experimental hulls 62/62. Seven optional differential checks pass. All 17,251 pinned captures and 71 synthetics per platform match. Current Windows capture of the public frame is byte-identical to pinned. Eight Windows frozen fixtures match, including 12 probe results. Linux: 24 runtime checks, two UBSan CPU targets, and five matched cold cases including eight probes. CLI OBJ/WRL bytes, installed headers, and 14 public exports match on both platforms. No pinned CDT symbols in either library.
- Final production vs `bd5161e`, Windows ReleaseFast `znver4`: 40 exact fresh processes. Cold wall fell 8.0% on frame, 7.5% on teapot, and 3.9% on Menger; process CPU fell 7.0%, 7.1%, and 3.7%. Each wall block favored the local build. Working set +0.3%/−1.2%/−1.5%; private commit +0.5%/−0.4%/−1.1%. Separate counted runs reproduce frame and teapot allocation counts above.
- File size vs the same pinned build: Windows static archive 784,148 → 628,070 B, DLL 786,944 → 743,424 B, benchmark executable 1,638,400 → 1,593,856 B. Linux static archive 743,252 → 599,152 B, shared library 845,816 → 773,048 B, benchmark executable 10,824,240 → 10,763,904 B. Optimized CDT kernel includes the range guard: 30,108 B COFF code with predicates.
- Evidence: `build/bench/cdt-arena/adoption/`. Performance results cover these workloads on one Windows host.
