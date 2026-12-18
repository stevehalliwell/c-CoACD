# Solver optimization experiments

Target: 100× where measured. Compare identical input bytes and settings. Keep cold solves, warm scored-cut reuse, and output lookups separate. See [performance plan](perf-plan.md) and [quality gates](README.md#quality-gates).

## 01 — Stack storage for Hausdorff KNN results

Change: replace two 10-entry heap vectors per query with fixed-size zeroed buffers. Keep KNN capacity, candidate and triangle order, fallback, and arithmetic unchanged. Native x64 uses 160 bytes of fixed result storage per query. `dumpbin` on `cost.obj` confirms four static `operator new` call sites inside the two query loops disappeared; remaining allocations are outside that change. No whole-run allocation or peak-memory claim.

Windows x64, Ryzen 5 7600, Zig 0.17 `fast` native. Serial ABBA on cube, L-prism, torus, and teapot body/lid. Two repetitions per batch; medians below use four samples per variant. Spot checked separately with two samples per variant and fixed probes. All six fixtures matched ordered hull bytes across builds and solver/cache modes.

- Teapot body: cold `4,885 → 4,800 ms`; fresh scored cuts `4,846 → 4,917 ms`; warm scored cuts `1,375 → 1,331 ms`.
- Teapot lid: cold `1,614 → 1,598 ms`; warm scored cuts `345 → 339 ms`.
- Torus: cold `463 → 461 ms`; warm scored cuts `60.6 → 58.8 ms`.
- Spot holdout: cold `2,456 → 2,453 ms`; warm scored cuts `500 → 488 ms`.

Both public PaMO derivatives also matched exact hull bytes. Their single candidate samples do not establish a gain: Voron `5,449 → 5,342 ms` cold; Menger `49,836 → 49,754 ms` cold. The three unchanged Menger cold samples spanned `47,777–59,263 ms`. Private gates and raw reports stay local.

Cold changes on the expensive fixtures overlap observed variation. No general end-to-end speedup claimed. Static and shared C99 tests passed. Keep the bounded buffers. Raw local reports: `build/bench/perf/nn-storage/`.

## 02 — Unused MCTS mesh and hull work

Stop copying the root mesh into MCTS states and calculating its area, volume, and hull. Reward reads only the existing part scores. Remove a discarded root hull in cut-path refinement. Keep part scoring, tie rules, geometry order, and RNG calls.

Serial baseline, isolated candidates, baseline replay. Three cold runs per batch. Identical ordered hull bytes on lid, body, repaired Voron, generated controls, and Spot. Times are medians in ms, baseline / candidate / baseline replay:

- Teapot lid: `1,674 / 1,545 / 1,688` (7.7% lower than first baseline).
- Teapot body: `5,090 / 4,668 / 5,053` (8.3% lower).
- Repaired Voron: `4,470 / 3,858 / 4,511` (13.7% lower).

All candidate samples were faster than the fastest unchanged sample for that fixture. Keep. No warm speedup measured. Raw local reports: `build/bench/perf/mcts-dead-work/`.

## 03 — Unused mesh copy in Clip

Isolated removal from the same baseline, same checks. Ordered bytes exact. Cold candidate medians: lid `1,704 ms`, body `5,052 ms`, Voron `4,501 ms`. All within unchanged sample ranges. No speedup claim; removal is cleanup only. Raw local reports: `build/bench/perf/clip-dead-copy/`.

## 04 — Reuse the winning MCTS rollout split

Retain the winning split meshes and scores. Do not clip, build hulls, or score that plane again. Keep strict first-minimum tie order and RNG calls. A nonempty candidate set with no usable cut takes the existing failure path instead of reading an uninitialized plane.

Isolated from experiments 01–03. Same baseline brackets as experiments 02–03. Three cold runs: lid `1,569 ms` (6.3% lower), body `4,724 ms` (7.2% lower), Voron `4,201 ms` (6.0% lower). All candidate samples beat the fastest unchanged sample for that fixture. Ordered hull bytes exact on these fixtures, generated controls and Spot. Generated controls and Spot also matched prepared, fresh and warm modes. Keep. The combined gain is not the sum of isolated results; test the combined build separately. Raw local reports: `build/bench/perf/mcts-winning-split/`.

## Combined checkpoint

Static and shared C99 tests passed. Ordered hull bytes match on the six original fixtures and all repaired timing inputs. Three cold runs per case: lid `1,664 ms`, body `5,089 ms`, Voron `4,249 ms`. Compared with experiment 02's unchanged medians, that is 0.6%, 0.0%, and 4.9% lower. The isolated gains did not add up in this batch. The later public repaired run had `3,677 ms` cold on Voron and `44,049 ms` cold on Menger, one sample each. Repeat against an interleaved baseline before claiming a combined gain.

## Combined profile

Identical sequential instrumentation in the pre-optimization and combined builds. Teapot body and repaired Voron matched ordered bytes against frozen references. Cold call counts, before and after:

- Teapot body: clip `6,901 → 5,974`; hull builds `16,611 → 12,215`; Hausdorff unchanged at `266`.
- Repaired Voron: clip `1,971 → 1,710`; hull builds `4,717 → 3,457`; Hausdorff unchanged at `36`.

The combined warm profile still scored `203` Hausdorff distances on teapot body (`1,352 ms` exclusive) and `17` on repaired Voron (`82 ms`). This is diagnostic, not a speed comparison. Removing search work did not remove finalization scoring. Raw local profiles: `build/bench/perf/profile-unoptimized/` and `profile-combined/`.

## 05 — KD-tree vector-reference view

Borrow existing ordered points instead of copying vectors in Hausdorff and pair-distance queries. Exact on the original fixtures. Reject this form: the body cold candidate took `4,938–5,120 ms`, versus `4,272–4,771 ms` in unchanged brackets. Its warm median also rose (`1,499 ms` vs `1,408` and `1,377 ms`). Removing copies did not pay for this adaptor. A span recheck removed the extra vector reference indirection and stayed exact, but body cold was `5,314 ms` versus `4,691` and `4,660 ms` medians in unchanged brackets. No repeatable body warm gain. Reject both variants. Raw local reports: `build/bench/perf/kdtree-point-view/` and `kdtree-point-span/`.

## 06 — Diagnostic: merge-score overlap across thresholds

Hash ordered points and triangles of both inputs to each merge score. Keep scoring unchanged. Public fixtures matched frozen hull bytes. Same-threshold replay matched all score inputs. Across fill at `0.08` and warm at `0.12`, the fill contained only `66/203` warm score inputs for the body and `2/17` for Voron. There were no duplicate warm score inputs within either run. This measures eligibility for exact memoization, not elapsed time or cache hits from a shipped implementation.

Do not rely on merge-score memoization alone for changing thresholds.

## 07 — Rejected: lazy merge scoring with the volume bound

Simulate delaying Hausdorff until the existing volume score, a lower bound on `max(volume, Hausdorff)`, can beat the true minimum. Preserve exact winning and stop scores. The diagnostic did not bypass work and both public fixtures stayed exact. It would reduce warm merge scoring on the body from `203` to `200` calls and leave Voron at `17`. Fill would go from `378` to `374` on the body and stay at `42` on Voron. Too little avoided work to justify changing the merger.

## 08 — Rejected: per-plane vertex sides

Classify each vertex once per cut, then load its side at each incident triangle. Keep coplanar face handling and traversal order. Exact with the native benchmark and Spot holdout. Three cold samples per batch: lid `1,305 / 1,301 / 1,293 ms`, body `3,984 / 3,987 / 3,940 ms`, repaired Voron `3,293 / 3,251 / 3,236 ms` (baseline / candidate / replay). Candidate did not beat the unchanged brackets. Do not add the side array. Raw local reports: `build/bench/perf/clip-plane-sides/`.

The later [packed side comparison](../records/tasks/compare-packed-clip-plane-sides.md) reused the existing scratch byte instead of adding an array. Different solver checkpoint and fixture settings; not a direct comparison with this result.

## 09 — Reuse the point-to-triangle plane normal

Use the three normalized components already computed for the plane. `CalFaceNormal` recomputed the same cross product and normalization. Do not change projection, direction tests, or ties. Exact on the five tuning fixtures, Spot, and repaired Voron.

Serial unchanged/candidate/replay, 2/3/2 samples. Warm medians in ms: body `1,312 / 1,192 / 1,343`, lid `337 / 297 / 340`, torus `58.6 / 50.5 / 59.7`, L-prism `27.1 / 23.6 / 27.6`. Every warm candidate sample beat every unchanged sample on those four. Body cold medians `4,065 / 3,982 / 4,169 ms` overlap in the first bracket; do not make a body cold claim. One sample each for Spot and repaired Voron verified exactness, not speed. Raw local reports: `build/bench/perf/hausdorff-normal-reuse/`.

## 10 — Borrow read-only clip scratch

Do not allocate copies of triangulation inputs or the overlap map used by `FaceOverlap`. Borrow the original collections until the helper returns. Exact on the tuning fixtures, Spot, and repaired Voron. Cold medians in ms, baseline / candidate / replay: body `4,306 / 4,367 / 4,337`, lid `1,395 / 1,390 / 1,419`. No measured speedup; keep to remove unnecessary allocations before the arena comparison. Raw local reports: `build/bench/perf/clip-borrow-scratch/`.

## 11 — Bounded clip arena

Reuse one lazily allocated `1 MiB` buffer per solver worker. Start the bump cursor at zero for each clip. Destroy clip-local containers before reuse. Allocate excess scratch separately and free it before leaving the clip. Clipped meshes and CDT's internal storage stay outside this arena. Reference: fixed caller-buffer and reset in `c-tool-starter/include/base.h`; no source vendored.

Diagnostic build, one cold solve per fixture, exact ordered hull bytes:

- Lid: `1,737` clips, `1,332,612` requests, `172,960 B` backing high-water, no spill.
- Body: `5,974` clips, `4,505,090` requests, `488,080 B` backing high-water, no spill.
- Repaired Voron: `1,710` clips, `4,252,159` requests, `1,030,104 B` backing high-water, `4` spill allocations across `4` clips. Peak live spill `68,040 B`.
- Repaired Menger: `24,318` clips, `41,516,081` requests, `1,048,568 B` backing high-water, `2,265` spill allocations across `41` clips. Peak live spill `434,944 B`.

One backing allocation per cold solve. Counts cover converted clip scratch only, not the whole solver. A forced `128 B` backing kept all generated cold outputs exact, with `470,511` spill allocations and no live spill bytes left at clip exit. Raw local reports: `build/bench/perf/clip-arena-count/`.

Candidate static and shared C99 checks passed (`10/10` build steps). Timing without instrumentation: exact on the five tuning fixtures, Spot, and repaired Voron. Two baseline / three candidate / two replay samples. Cold medians in ms: body `5,213 / 4,796 / 4,881`, lid `1,387 / 1,343 / 1,519`. A body replay sample at `4,312 ms` beat two candidate samples. Body warm under this bracket `1,515 / 1,546 / 1,440 ms`. No cold body or warm gain established in that bracket. Raw local reports: `build/bench/perf/clip-arena/`.

Cold retest (`ABBA BAAB`, four samples per variant) stayed exact. Lid `1,721 → 1,650 ms` (4.1% lower); every candidate sample beat every baseline sample. Body `5,265 → 5,074 ms` and Voron `4,572 → 4,483 ms` have overlapping sample ranges. Keep for the measured reduction in heap traffic and the lid cold gain. Do not attribute a warm gain to the arena.

Combined start-of-series checkpoint (`0525359`): static/shared C99 passed. All 12 frozen fixtures matched ordered hull bytes, including four anonymous derivatives. One cold-only private case needed a retry with its cold reference; the failed reference check did not run the solver.

## 12 — Move MCTS meshes and borrow child lists

Move split meshes into their owning parts. Keep survivor order when updating rollout parts. Borrow child lists and reuse backup-path capacity. This removes copies but still allocates node and mesh backing. The five tuning fixtures, Spot, and repaired Voron matched exact bytes. Cold medians in ms, baseline / candidate / replay: body `4,494 / 4,249 / 4,228`, lid `1,310 / 1,394 / 1,427`. No repeatable cold gain. Keep separate from the node storage change. Raw local reports: `build/bench/perf/mcts-move-storage/`.

## 13 — Contiguous MCTS node pool

Reserve and reuse node storage per solve. Use indices for child links so growth does not invalidate them. Keep child insertion order. Mesh payloads remain separately allocated. Exact on tuning fixtures, Spot, and repaired Voron. Cold medians in ms, baseline / candidate / replay: lid `1,480 / 1,292 / 1,309`, body `4,628 / 4,269 / 4,125`. The unchanged replay was faster than the candidate body median. Defer the wider tree change; no repeatable speedup established. Raw local reports: `build/bench/perf/mcts-node-pool/`.

## 14 — Remove merge query and matrix allocations

Use initialized scalars for single-neighbor queries instead of two size-one vectors per point. Borrow the merge cost matrix when scanning for its first minimum. Keep the query order and tie rule. Exact on tuning fixtures, Spot, and repaired Voron. Body cold medians in ms, baseline / candidate / replay: `4,134 / 4,117 / 4,157`; warm `1,217 / 1,212 / 1,225`. Sample ranges overlap. Keep the direct storage changes; no wall-time claim. Raw local reports: `build/bench/perf/merge-query-storage/`.

## 15 — Raise clip backing to 2 MiB

Same arena and lazy allocation; keep heap fallback beyond the cap. Diagnostic cold solves reused one backing each and stayed exact. Voron spills `4 → 0`, backing high-water `1,098,144 B`; Menger spills `2,265 → 0`, backing high-water `1,469,672 B`. The diagnostic request counts were unchanged.

Native ABBA, two cold samples per variant. Both repaired outputs exact. Medians in ms, `1 MiB → 2 MiB`: Menger `38,301 → 37,439`, Voron `3,479 → 3,541`. Both sample ranges overlap. Keep `2 MiB` for the measured spill reduction, not a wall-time claim. Raw local reports: `build/bench/perf/clip-arena-2m/`.

## 16 — Dense border remapping

Use one-based arrays for border compaction indices and overlap marks. Do not allocate overlap marks when there are no overlap points. Keep the flood-fill traversal and border insertion order. Exact in the cold brackets, Spot holdout, and both public repaired cases.

Cold `ABBA BAAB`, four samples per variant against the `1 MiB` checkpoint. Medians in ms: lid `1,304 → 1,294`, body `4,067 → 3,957`, Voron `3,816 → 3,374`. Sample ranges overlap on all three. Keep to replace per-entry tree work; no repeatable wall-time claim. Raw local reports: `build/bench/perf/clip-dense-remap/`.

## 17 — Reuse BVH query bounds in preparation

Compute the triangle's AABB once before traversal. Keep node visit order, leaf tests, and arithmetic. Copy the tree's working mesh directly from the input, not through a second copy. The two original public rejects still failed qualification. Both repaired cold outputs matched ordered hull bytes.

Preparation-only ABBA, 10 samples per variant, mesh load excluded. Medians in ms: teapot body `20.3 → 17.9` (11.6% lower), Menger `200.8 → 173.8` (13.5% lower). All candidate samples beat all baseline samples for both. Voron `89.8 → 81.4` with overlapping ranges. Keep; these are preparation gains, not cold solve gains. Raw local reports: `build/bench/perf/prepare-bvh-bounds/`.

## 18 — Flat edge table for manifold validation

Reserve one array for directed edges. Sort scratch records by canonical endpoints and direction; do not reorder the input triangles. Reject duplicate directions before missing reverses, as before. Release edge scratch before building the BVH. The two original public rejects still failed qualification. Both public repaired cold outputs matched ordered hull bytes.

Preparation-only ABBA, 10 samples per variant. Medians in ms: body `21.3 → 15.9` (25.3% lower), Voron `92.7 → 53.5` (42.3% lower), Menger `200.2 → 148.5` (25.8% lower). Every candidate sample beat every baseline sample on all three. Keep; this was isolated from the BVH change. Do not add the isolated percentages. Raw local reports: `build/bench/perf/prepare-edge-table/`.

## 19 — Combined preparation checkpoint

Compare `4007770` with the unchanged pre-BVH build. Preparation-only ABBA, 10 samples per variant. Medians in ms: body `25.38 → 13.19` (48.0% lower), Voron `115.44 → 52.44` (54.6% lower), Menger `244.04 → 152.04` (37.7% lower). All sample ranges disjoint. No cold solve claim. Both original public rejects still failed qualification. Both repaired public and four anonymous cold outputs matched frozen references. The anonymous replay used matching full/cold-only reference scopes.

Static/shared C99 passed at `d85634b` and `4007770` (`10/10` build steps each). The separate instrumented 2 MiB clip arena build matched all four anonymous cold outputs: one backing per solve, zero clip-arena spills, maximum high-water `1,286,136 B`. These are clip-arena counts, not whole-process allocation counts.

## 20 — Ordered border lookup grid (deferred)

Cold diagnostics at `07214b9`: Menger visited `674,854,728` candidate entries, Voron `117,262,824`, body `30,439,778`. With at least 64 border points, the scans accounted for 93%, 97%, and 72% of those visits, respectively. Counts alone did not predict solver gains.

Tested a clip-arena grid on two projected axes. Kept linear lookup below 64 points or outside the indexed range. Checked the original strict three-axis tolerance and selected the first matching insertion index. Differential lookup checks passed; cold fixtures and Spot matched ordered hull bytes. Two cold samples per variant (`ABBA`), medians in ms: Menger `36,856 → 36,547`, Voron `3,361 → 3,340`, body `4,062 → 3,955`. Only body had disjoint ranges. Defer the index: small body gain, no clear gain on the two larger scan workloads. Raw local reports: `build/bench/perf/clip-border-index/`.

## 21 — Reuse merge scoring buffers (deferred)

Try caller-owned merged meshes, hull input, samples, triangle IDs, and point clouds. No score or output cache. Exact on tuning, Spot and Voron. Lid warm medians in ms, unchanged/candidate/replay: `352 / 304 / 336`, disjoint ranges. Body warm `1,281 / 1,211 / 1,352`, overlapping ranges. Body cold `3,829 / 3,904 / 4,239`; candidate slower than both initial samples. Defer pending a better-isolated finalization test. Raw local reports: `build/bench/perf/merge-score-workspace/`.

## 22 — Stateless two-dimensional Sobol sampling

Keep the 30-bit direction numbers and float conversion from `i4_sobol`. Use a read-only 1,024-point prefix and a Gray-code lookup for larger indices. Fill the caller's sample and advance its index. No previous-index replay, shared mutable state, or sampling mutex. Preserve RNG draws and triangle order.

Differential check: bit-identical against the original across 100,000 sequential indices and 10,000 randomly restarted sequences. Check a high-bit direction and the original range limit. Tuning, Spot, and Voron matched ordered hull bytes.

Warm medians in ms, unchanged/candidate/replay: body `1,202 / 1,148 / 1,208`, lid `307 / 286 / 298`. All candidate warm samples beat both unchanged brackets on these two fixtures. Cold ranges overlap. Raw local reports: `build/bench/perf/sobol-random-access/`.

## 23 — Flat MCTS workspace

One aggregate per worker. Reset part and node cursors per search, and rewind rollout-only parts after each rollout. States carry ordered part indices, costs, and move cursors, not mesh copies. Store split meshes once. Reuse trial meshes, hull outputs, and path buffers. No separate node or state `new`/`delete`. Vectors still grow if backing runs out. `FindMctsCut` writes the plane through the caller's reference.

Exact on tuning, Spot, and both public and all four anonymous repaired derivatives (cold-only replay for derivatives except the full Voron check). Static/shared C99 passed. Cold medians in ms, unchanged/candidate/replay: lid `1,306 / 1,215 / 1,458`, body `3,934 / 3,676 / 4,140`. Lid ranges disjoint, body ranges overlap. No warm claim. Raw local reports: `build/bench/perf/mcts-flat-workspace/`.

## 24 — Stop Hausdorff refinement below the running maximum

Keep the same KNN results and traversal. Stop testing triangles once a query's running minimum cannot raise the global maximum. Only use the new exit at or below the nearest-sample fallback cutoff (`10`); above it, the fallback could still change the result. Keep the original near-zero exit. Exact on the tuning fixtures, Spot, and Voron.

Isolated from `4007770`. Body cold `3,850 / 3,377 / 3,862 ms` and lid cold `1,198 / 1,091 / 1,259 ms` (unchanged/candidate/replay). Body warm `1,216 / 791 / 1,213 ms`, lid warm `299 / 204 / 304 ms`. Candidate ranges disjoint from both brackets for these runs. Warm medians 32–35% lower than the first unchanged bracket. Raw local reports: `build/bench/perf/hausdorff-max-bound/`.

## 25 — Flat MCTS and Sobol checkpoint

Replay combined `10ba93a` against `4007770` without the later Hausdorff early-out. Ordered hull bytes matched on all 12 frozen fixtures. Static/shared C99 and Sobol differential test passed (`12/12` build steps). Cold lid medians `1,480 / 1,201 / 1,346 ms` and warm lid `353 / 291 / 340 ms` (unchanged/candidate/replay). Body ranges overlap. Do not add isolated percentages. Raw local reports: `build/bench/perf/flat-sobol-checkpoint/`.

## 26 — Scoped allocation profile after Hausdorff early-out

Instrument `cbd8061`. Count ordinary C++ `new`/`new[]` and Bullet aligned allocation requests inside solver scopes. No claim about all heap traffic, live bytes, or speed from instrumented runs. Body, Voron, and Menger matched frozen references.

- Cold body: clip exclusive `1,080 ms` outside nested triangulation; CDT `3,148,088` allocations and `498 ms`; QuickHull construction and emission `3,732,898` allocations and `985 ms`. Bullet `17,968` allocations and `58 ms`.
- Cold Menger: clip exclusive `11,554 ms`; CDT `28,090,404` allocations and `4,933 ms`; QuickHull construction and emission `12,118,267` allocations and `5,612 ms`.
- Warm body: Hausdorff `203` calls, `724 ms` exclusive. Cold improvement still needs clipping and hull work; warm improvement still needs scoring work.

Raw local reports: `build/bench/perf/peak-work-profile/`.

## 27 — Caller-owned decomposition output

`Compute` consumes the input mesh buffers and fills a caller-provided vector. Reuse worker result slots and swap frontier vectors. Move completed meshes and hulls in index order; do not copy them to compact the frontier, enter finalization, or construct public meshes. Internal `RunDecomposition` writes through an output reference. Preserve the public C and C++ signatures.

Exact on all 12 frozen fixtures at the combined checkpoint with the Hausdorff early-out. Static/shared C99 and Sobol tests passed (`12/12` build steps). Body cold medians `3,711 / 3,661 / 3,289 ms`, body warm `848 / 832 / 774 ms` (unchanged/candidate/replay). Unchanged replay was faster; keep the ownership and copy reduction, not a wall-time claim. Raw local reports: `build/bench/perf/output-current/`.

## 28 — Stop scoring rollout splits that cannot win

Score the positive half first. If its score already equals or exceeds the current best split score, the maximum of the two halves cannot win. Skip the negative half's hull and volume score. Keep clip order, strict tie rule, and RNG draws. Exact on lid, body, Voron, and Spot.

Isolated from `cbd8061`. Cold ABBA, two samples per variant: body `3,244 → 3,158 ms` (2.6% lower), Voron `3,160 → 3,040 ms` (3.8% lower). Both ranges disjoint. Lid ranges overlap. No warm claim. Raw local reports: `build/bench/perf/rollout-score-bound/`.

## 29 — Lazy Bullet pool slots (deferred)

Borrow the point vector through both Bullet hull entry points. Construct pool slots as needed instead of writing free-list links across every slab. Keep the recycled-slot LIFO order. Exact on lid, body, Voron, and Spot. Two cold samples per variant (ABBA): body `3,118 → 3,128 ms`, Voron `3,029 → 2,975 ms`, lid `1,039 → 1,036 ms`. Ranges overlap. Defer; Bullet is a small share of current cold time. Raw local reports: `build/bench/perf/bullet-hull-storage/`.

## 30 — Count repeat rollout proposals before caching

Instrument `cbd8061` without caching or skipping work. Count repeated visits to the same stable tree part within each search. Order and RNG unchanged; all instrumented cold results matched references.

No repeated stable-part clip proposals in the lid, body, Voron, or Menger rollouts (`810`, `2,781`, `783`, and `11,340` proposals). Do not cache these splits. Retaining the first split for every eligible part would have held up to `51,012,864 B` of point and triangle payload on Menger alone, excluding vector overhead and spare capacity. This does not count equivalent geometry under different part indices.

The first-side score bound would skip `124`, `838`, `213`, and `2,325` negative-side hull builds on those four fixtures, respectively. Raw local reports: `build/bench/perf/rollout-repeat-profile/`.

## 31 — Combined rollout, output, and Hausdorff checkpoint

Verify `00fdfd0` against `4007770`. All 12 frozen fixtures matched ordered hull bytes. Static/shared C99 and Sobol tests passed (`12/12` build steps).

Unchanged/candidate/replay medians in ms: body cold `3,893 / 3,141 / 3,879`, body warm `1,217 / 763 / 1,211`, lid cold `1,249 / 1,059 / 1,241`, lid warm `317 / 193 / 311`. This comparison excludes the later QuickHull experiment. Raw local reports: `build/bench/perf/rollout-output-checkpoint/`.

## 32 — Inline CDT flip stack (deferred)

Try 32 inline triangle IDs per vertex insertion, with vector overflow. Fill the stack through caller references. Preserve LIFO order and triangulation. Both public repaired fixtures matched cold ordered hull bytes. ABBA, two samples per variant: Menger `31,419 → 30,989 ms`, Voron `3,103 → 3,099 ms`. Ranges overlap. Do not carry the CDT patch for this result. Raw local reports: `build/bench/perf/cdt-flip-stack/`.

## 33 — Reuse QuickHull scratch and emit into caller storage

One QuickHull workspace per search worker. Reuse float input conversion, face traversal, index remap, and point-list backing. Emit directly into the caller's `Model`. Keep face visitation, first-encounter vertex numbering, winding, and Bullet fallback. Keep output geometry separate from scratch.

Isolated from `cbd8061`. Cold medians in ms, unchanged/candidate/replay: body `3,045 / 2,720 / 3,209`, lid `976 / 889 / 1,056`. Both candidate ranges disjoint from the two unchanged brackets. No warm claim. Exact on tuning, Spot, and Voron in the isolated run. Combined checkpoint matched all 12 frozen fixtures, with C99, Sobol, and 2,000 QuickHull reuse differential cases passing (`14/14` build steps). Raw local reports: `build/bench/perf/quickhull-caller-storage/` and `build/bench/perf/quickhull-current/`.

## 34 — Canonical clip edge lookup

Use one arena-backed hash entry per undirected cut edge, not duplicate tree entries. Return the border index from the insertion lookup. Keep first-match border deduplication, triangle winding, and corner alias overwrites. Differential clip check: 1,171 ordered outputs identical, including oblique planes and planes through vertices or faces. Tuning subset and both public repaired cold fixtures matched frozen references.

Isolated from `00fdfd0`. Cold ABBA, two samples per variant: lid `1,039 → 1,010 ms`, body `3,135 → 3,027 ms`, Voron `2,975 → 2,854 ms`. Candidate and unchanged ranges disjoint on all three. No Menger timing claim. Raw local reports: `build/bench/perf/clip-edge-table/`.

## 35 — Skip adjacent repeated Hausdorff triangle tests (deferred)

Skip a neighbor's distance test if it names the same triangle as the preceding neighbor. KNN, query order, and minimum/tie behavior unchanged. Exact on tuning and Spot. Two warm samples per variant: body `762 → 755 ms`, lid `194 → 195 ms`. Overlapping ranges; defer. Raw local reports: `build/bench/perf/hausdorff-adjacent-triangle/`.

## 36 — QuickHull allocation replay

Repeat the `cbd8061` scoped diagnostic with only QuickHull reuse added. All three cold fixtures match ordered hull bytes. Hull call counts unchanged. QuickHull construction plus emission allocation requests: body `3,732,898 → 108,523`, Voron `1,991,707 → 268,696`, Menger `12,118,267 → 1,200,779`. Counts include only the instrumented allocation paths, not live bytes or all solver allocations. Raw local reports: `build/bench/perf/quickhull-alloc-profile/`.

## 37 — Directed cap adjacency lookup

Use arena-backed hash lookup for directed edge adjacency and boundary membership. Reuse iterators instead of searching again. Never iterate hash containers to emit geometry. Keep face insertion, adjacency direction priority, and flood-fill order.

Isolated from `3899b69`. Cold ABBA, two samples per variant, medians: lid `938 → 797 ms`, body `2,942 → 2,418 ms`, Voron `2,926 → 2,168 ms`. All candidate samples faster than both unchanged brackets. Timing drift between unchanged brackets; do not add these gains to other isolated experiments. Exact on both public repaired cold fixtures. The port on top of canonical border-edge lookup matched 1,171 differential clip outputs and all 12 frozen fixtures; Zig tests `14/14`. No warm or Menger timing claim. Raw local reports: `build/bench/perf/clip-cap-adjacency/` and `build/bench/perf/clip-cap-current/`.

## 38 — Reuse mesh slots during ternary refinement (deferred)

Reuse search part backing after the best path is selected. Erase only part references, not meshes. Preserve survivor order, score comparison, and failure handling. First body bracket `3,212 → 2,888 ms` with timing drift; lid and Voron overlapped. Retest from `35b52c5`: cold body `2,275 → 2,271 ms`, lid `763 → 763 ms`, Voron `2,122 → 2,084 ms`. All ranges overlap. Both trials exact on their tested fixtures. Raw local reports: `build/bench/perf/refine-reuse/` and `build/bench/perf/refine-cap-current/`.

## 39 — Cache triangle plane coefficients during Hausdorff (deferred)

128 fixed direct-mapped slots. Reset tags between mesh directions. Keep KNN, triangle distances, and the fallback unchanged. Exact on all public fixtures. Warm ABBA, two samples per variant: body `780 → 807 ms`, lid `200 → 199 ms`. Ranges overlap; do not retain. Raw local reports: `build/bench/perf/hausdorff-face-plane-cache/`.

## 40 — Fold cap boundary directions

Replace two membership sets with one mask per undirected cap edge. Keep adjacency separate in this first trial. Exact cold on tuning subset and both public repairs. Body `2,313 → 2,281 ms`, ranges disjoint; lid `788 → 778 ms` and Voron `2,117 → 2,108 ms` overlap. Do not retain this intermediate layout; test one lookup for both membership and adjacency. Raw local reports: `build/bench/perf/clip-cap-boundary/`.

## 41 — One lookup for cap edge adjacency and membership

Use one canonical edge entry for the boundary mask and directed face pair. A repeated same-direction face replaces the pair. A reverse face updates only the second slot. Keep self-edge priority and flood-fill order. Differential check: 50,000 ordered results matched, including repeated and reversed edges, self-edges, and invalid CDT vertex IDs.

Cold BAAB from `35b52c5`: lid `909 → 853 ms`, body `2,626 → 2,429 ms`, Voron `2,498 → 2,172 ms`. Two samples per variant, disjoint ranges. Timing drift; do not add the gains to previous brackets. All 12 frozen fixtures exact, Zig tests `14/14`. Raw local reports: `build/bench/perf/clip-cap-single-lookup/`.

## 42 — Start Hausdorff at the volume score floor (deferred)

The combined score takes the maximum of volume and Hausdorff. Seed the Hausdorff search maximum with the volume score. Preserve sample draws and the nearest-sample fallback. All public fixtures exact; 22,528 differential checks include the fallback boundary and nonfinite floors. Warm ABBA: body `749 → 791 ms`, lid `190 → 194 ms`. Two samples per variant; no gain. Raw local reports: `build/bench/perf/hausdorff-volume-floor/`.

## 43 — Accumulated speedup checkpoint

ABBA, two samples per build, single-threaded native Zig `fast`. Compare `876b779` with the benchmark-only `--cold-only` switch against `cd8c15f`; both timed the same pinned inputs and settings. All 28 case reports exact. Every candidate sample faster than both unchanged samples for the comparisons below. Do not add isolated speedups.

Cold medians, unchanged → checkpoint:

- Body: `5,610 → 2,236 ms` (`2.51×`).
- Lid: `1,801 → 748 ms` (`2.41×`).
- Torus: `555 → 206 ms` (`2.70×`).
- Repaired Voron: `5,156 → 2,072 ms` (`2.49×`).
- Repaired Menger: `54,943 → 23,275 ms` (`2.36×`).

Warm scored-cut medians: body `1,504 → 773 ms` (`1.95×`), lid `379 → 195 ms` (`1.94×`), torus `69.3 → 32.3 ms` (`2.15×`). Cold includes preparation. No final-output lookup measured. The `100×` cold target is not met. Raw local reports: `build/bench/perf/accumulated-speedup/`.

## 44 — Fixed-capacity nearest-neighbor result set (deferred)

Store ten distance/index pairs inline. Preserve nanoflann traversal and tie behavior. Passed 48,000 differential queries with each tie policy, including empty, short, and tied inputs. All public fixtures exact. Warm ABBA from `35b52c5`: body `813 → 853 ms`, lid `207 → 213 ms`, overlapping ranges. Cold lid was slower in both candidate samples. Raw local reports: `build/bench/perf/hausdorff-fixed-knn/`.

## 45 — Flat cap edge table (deferred)

Use arena-backed open addressing instead of hash nodes. Exact cold on tuning subset and both public repairs. BAAB from `cd8c15f`: body `2,212 → 2,257 ms`, Voron `2,021 → 2,061 ms`; both candidate samples slower. Lid ranges overlap. Keep the canonical hash table. Raw local reports: `build/bench/perf/clip-cap-flat-table/`.

## 46 — Cold work profile after clipping and QuickHull changes

Scoped diagnostic on `cd8c15f`, exact on lid, body, Voron, and Menger. Exclusive times below identify hot work, not speedup. QuickHull combines construction and emission, excluding Bullet fallback. Allocation counts cover instrumented `new`/`new[]` and Bullet requests only.

- Body: Hausdorff `818 ms`, QuickHull `516 ms`, CDT `386 ms`, clip outside cap work `215 ms`, cap filtering `83 ms`.
- Voron: QuickHull `762 ms`, clip outside cap work `520 ms`, CDT `402 ms`, cap filtering `94 ms`, Hausdorff `90 ms`.
- Menger: Hausdorff `10,063 ms`, CDT `4,021 ms`, QuickHull `3,633 ms`, clip outside cap work `2,736 ms`, cap filtering `845 ms`.

CDT still made `3,148,088` counted requests on body and `28,090,404` on Menger. Hausdorff is now the largest measured scope on both. Raw local reports: `build/bench/perf/cap-current-work-profile/`.

## 47 — Borrow source vectors during KD-tree setup

Remove two vector copies per nonempty Hausdorff call and three per nonempty pair-distance call. Keep the same cloud layout, tree build, and neighbor order. Warm ABBA, two samples per variant: body `738 → 739 ms`, lid `186 → 184 ms`; ranges overlap. Retain for allocation removal, not a speed claim. All 12 frozen fixtures exact; Zig tests `14/14`. Raw local reports: `build/bench/perf/kdtree-cloud-copy/`.

## 48 — Split Hausdorff work and verify copy removal

Cold diagnostic on `e01b614`. Body exclusive scopes: setup `53 ms`, KNN `687 ms`, face loop `71 ms`. Menger: setup `722 ms`, KNN `8,438 ms`, face loop `793 ms`. Timers inside each query perturb cost; use for hotspot ranking, not speedup. Exact on lid, body, Voron, and Menger.

Body counted allocations confirm copy removal: Hausdorff `1,596 → 1,064` across 266 calls; pair distance `4,700 → 1,880` across 940 calls. Raw local reports: `build/bench/perf/hausdorff-work-split/`.

## 49 — Reuse scoring arrays per worker

Reuse sample points, face IDs, and KD point clouds across partition scoring, merge, and extrusion. Clear sample lengths before each fill. Overwrite clouds only after the prior trees are gone. Buffers grow on demand and drop with their worker. No cached scores or output geometry refer to scratch. Node pools and index arrays still allocate per query.

Cold diagnostic, ordinary allocation requests in sampling, Hausdorff setup, and pair distance only: lid `2,800 → 216`, body `15,466 → 1,532`, Voron `1,976 → 188`, Menger `92,194 → 18,062`. Retained vector payload at solve end: lid `794,800 B`, body `1,060,944 B`, Voron `539,832 B`, Menger `7,482,208 B`. These are not process peaks. Separate Menger KD node pool counter: `38,479` block allocations, `1,556,480 B` peak live backing, zero live at solve end.

Native warm ABBA from `e01b614`: body `752 → 750 ms` (overlap), lid `187 → 182 ms` (ranges disjoint by `0.8 ms`). Cold ranges overlap. Retain for allocation reduction, not a timing claim. All 12 frozen fixtures exact; Zig tests `16/16`, including 40 fresh-vs-reused score/RNG cases. Standard-thread process source compiled; optional threaded runtime not measured. Raw local reports: `build/bench/perf/score-scratch/` and `build/bench/perf/score-scratch-profile/`.

## 50 — Reuse KD node backing across score queries

Both live Hausdorff trees borrow from one worker-owned node buffer. Start at `64 KiB`; grow only between queries to the observed peak block demand rounded up to a power of two. A query-scoped monotonic resource releases overflow after the last tree. Default nanoflann users still own their blocks. This is growable backing, not virtual address reservation.

Count actual KD node backing and spill requests, not logical blocks. Cold lid `626 → 4`, body `2,975 → 4`, Voron `285 → 3`, Menger `38,479 → 6`. Menger retained `2,097,152 B`, with `1,966,208 B` peak live spill and zero live spill on return. Body retained `524,288 B`. Exact on all 12 frozen fixtures; Zig `16/16`; 48,000 ordered KNN comparisons with forced overflow matched the default pool. Standard-thread process source compiled; threaded runtime not measured.

Initial native bracket showed slower warm lid (`199 → 247 ms`), with timing drift across phases. Focused interleaved replay, four samples per variant, overlapped at `190 → 193 ms`; cold lid also overlapped. Keep for allocation reduction, not a speed claim. Raw local reports: `build/bench/perf/kd-node-backing/`, `build/bench/perf/kd-node-backing-profile/`, and `build/bench/perf/kd-node-backing-lid-replay/`.

## 51 — Round KD backing to 64 KiB increments (deferred)

Exact cold on lid, body, and both public repairs. Menger retained `1,572,864 B` instead of `2,097,152 B`, but grew six times instead of twice. Spills increased `4 → 8`; peak live spill rose `1,966,208 → 3,014,688 B`. Keep power-of-two growth until backing can grow without replacing its allocation. Raw local reports: `build/bench/perf/kd-node-64k/`.

## 52 — Put KD index arrays in the node arena

Use the same query resource for the permutation arrays and node blocks. Only scoring opts in; nanoflann defaults and serialization format stay unchanged. Reset after both trees are gone. Remove separate permutation heap allocations: two per nonempty Hausdorff comparison and one per pair-distance query. The 1,068 Hausdorff calls and 15,855 pair queries from the cold Menger profile account for 17,991 array allocations before this change.

In the instrumented Menger solve, shared arena demand was `2,308,848 B`. The growable backing retained `4,194,304 B` after three allocations and made four upstream requests during growth. Peak live spill was `4,194,336 B`; no live spill at solve end. Body retained `524,288 B` with two backing allocations and three upstream requests. These are arena counts, not total solver allocations.

Warm ABBA from `8b80fa7`: body `776 → 782 ms`, lid `189 → 195 ms`. Ranges overlap; cold ranges overlap with timing drift. Retain for fewer allocations, not a speed claim. All 12 frozen fixtures exact; Zig `16/16`; 48,000 differential KNN queries and a save/load round trip passed with a borrowed allocator. Raw local reports: `build/bench/perf/kd-index-arena/` and `build/bench/perf/kd-index-arena-profile/`.

## 53 — Accumulated checkpoint after allocation work

Serial native `fast` ABBA, `876b779` plus the benchmark-only `--cold-only` switch vs `26d5b41`. Two samples per variant; all 28 case reports exact. The runner failed to write its final status after an in-place script edit, but all four phase TSVs and all eight repaired reports completed and passed grade checks. Use the completed measurements, not the missing status file. Raw local reports: `build/bench/perf/kd-index-accumulated-speedup/`.

Cold baseline → current medians in ms: cube `55.56 → 45.17` (`1.23×`), L-prism `101.06 → 61.82` (`1.63×`), torus `532.64 → 226.15` (`2.36×`), body `5534.68 → 2589.56` (`2.14×`), lid `1690.72 → 736.24` (`2.30×`), repaired Voron `5149.82 → 2058.05` (`2.50×`), repaired Menger `52639.84 → 25322.03` (`2.08×`). All seven ranges disjoint. Warm scored-cut torus `1.94×`, body `1.86×`, lid `2.01×`, L-prism `1.52×`, ranges disjoint. Cube warm overlapped at about `0.01–0.02 ms`. No direct final-output lookup measured. Do not attribute drift vs experiment 43 to the allocation changes.

## 54 — Direct comparison with the original Zig/C99 fork

Baseline `d4b340e` (same tree as `c8c2f6a`) plus the identical benchmark and log-quieting patch. No solver changes in the baseline overlay. Candidate `26d5b41`. Single-threaded native Zig `fast`, serial ABBA, two samples per variant. All 28 case reports matched exact ordered hull bytes. Cold includes preparation; repaired inputs are pinned and timed cold only. Median ms, original → current:

- Cube `50.80 → 43.73` (`1.16×`), L-prism `101.39 → 64.06` (`1.58×`).
- Torus `540.71 → 203.71` (`2.65×`), body `5519.00 → 2210.46` (`2.50×`), lid `1656.00 → 733.35` (`2.26×`).
- Repaired Voron `4908.21 → 2008.29` (`2.44×`), repaired Menger `52717.80 → 22415.53` (`2.35×`).

All cold ranges disjoint. Prepared solves on torus/body/lid `2.56×/2.55×/2.25×`; warm scored-cut `2.13×/2.22×/1.88×`; ranges disjoint. Warm L-prism `1.58×`. Warm cube was slower in this bracket (`0.018 → 0.136 ms`) but did not separate in experiment 53. Do not generalize that sub-millisecond result. No direct final-output lookup measured. Raw local reports: `build/bench/perf/original-zig-fork-comparison/`.

## 55 — Flat cap flood-fill queue and cold work timeline

Read boundary seed edges in place. Append generated edges to one contiguous queue in the clip arena and visit by index. Each emitted triangle contributes at most two edges. Keep the existing heap spill path for larger clips. The diagnostic saw one queue reservation per cap filter: body `5,944`, Voron `1,557`, Menger `24,215`; largest single queue reservations `17,872 B`, `39,696 B`, `56,704 B`. No queue reservation spilled on these three cold runs. This is not an allocation-free clip or solve.

Native cold ABBA vs the unchanged `26d5b41` solver, two samples per variant. Median ms: body `2,256 → 2,224`, Voron `2,050 → 2,031`, Menger `22,912 → 22,741`. Repaired ranges overlap; no general speed claim. Keep for simpler traversal and bounded queue requests. All 12 frozen fixtures exact, 50,000 cap-order differential cases byte-identical, Zig tests `16/16` steps.

[Cold timeline](cold-timeline.svg): one serial diagnostic cold solve per fixture, all exact. Body: partition `1,473 ms`, merge `723 ms` (`654 ms` in Hausdorff). Voron: partition `1,907 ms` of `2,024 ms` total; hull `713 ms`, clip excluding cap work `490 ms`, triangulation `401 ms` in partition. Menger: partition `13.26 s`, merge `9.27 s` (`8.67 s` in Hausdorff). Trace phases are chronological; work times exclude nested timed scopes. See [trace and render instructions](README.md#cold-timeline).

Separate instrumented `RolloutSplit` run: each batch retained one of three candidates. Body kept `927 / 2,781`, Voron `261 / 783`, Menger `3,780 / 11,340`. Existing first-side bound rejected `838`, `213`, and `2,325` before building the second hull, but after clipping. Rollout loop time minus final winning candidate time: body `366 ms` (~17% of instrumented cold), Voron `549 ms` (~28%), Menger `3,315 ms` (~15%). Includes loop overhead; an oracle ceiling for this rollout loop, **not** achievable savings or all search work. Every proposed candidate clipped successfully on these fixtures. Raw local reports: `build/bench/perf/cap-fifo-current/`.

## 56 — Pre-clip rollout rejection (count only; defer this bound)

Test whether a cheap lower bound can reject a rollout plane before `Clip`. The first successful cut sets the incumbent. Later cuts can be rejected only against the **then-current** best, not the final winner. Keep every reference clip, hull, comparison, swap, and RNG draw. For candidates already rejected by the first-side check, score the negative side separately in probe scratch, outside the reference-work timer.

Witness: find 14 directional extrema among original vertices strictly on each side; sum the two witness hull volumes `S`. With parent volume `V`, ideal closed geometry gives `max(child volume deficit) >= max(0, (S - V) / 2)`. Convert the deficit with the same `ComputeRv` scale. This assumes volume conservation and hull containment; float hulls, clipping tolerance, degeneracy and Bullet fallback prevent treating the formula as a proven numerical bound. Also evaluate this formula with the reference child hull volumes *after clipping* to test its potential. That second measurement is not a pre-clip implementation.

One serial native diagnostic cold run each. All three exact against frozen references; zero failed clips. `Gross` measures reference clip/hull/score time on predicted rejections, stopping at the existing early-out where applicable. `Cost` covers all eligible witness evaluations, including one parent volume scan per batch. Excludes logging and post-hoc validation.

| Fixture | Eligible / proposed | Witness rejections | Gross | Cost | Full-hull diagnostic |
|---|---:|---:|---:|---:|---:|
| Repaired Voron | 522 / 783 | 43 | 27.7 ms | 74.0 ms | 187 hits, 222.2 ms gross |
| Teapot body | 1,854 / 2,781 | 170 | 25.3 ms | 43.8 ms | 714 hits, 126.1 ms gross |
| Repaired Menger | 7,560 / 11,340 | 146 | 133.5 ms | 508.7 ms | 1,553 hits, 799.9 ms gross |

Neither prediction exceeded the reference candidate score or falsely rejected an incumbent improvement in these runs. No production skip; fixture replay is not an admissibility proof. Defer this scan and two witness hull builds: **even a free skip on every hit would not recover the probe cost**. These figures are diagnostic, not uninstrumented speed changes.

On Voron, only **285** of the 522 eligible cuts failed to improve the incumbent, accounting for **327.6 ms** of reference candidate work. The prior `549 ms` hindsight figure also included intermediate winners; it overstates the opportunity for this incumbent-only rule. Revisit only with a cheaper witness or independently useful side-volume information. The next distinct experiment is query removal during Menger merge.

Replay on a disposable copy of the current source tree including `bench/probes/`: apply `git apply bench/probes/preclip_bound.patch` at its root. Build the normal serial native `fast` benchmark, then run one `--cold-only --repeat 1` case per process with its frozen reference. Save stderr per fixture. Run `python scripts/summarize-preclip-probe.py LOG [LOG ...]` and check each TSV grade separately. Raw local reports: `build/bench/perf/preclip-bound-56/`.

## 57 — Reuse a KNN witness during merge (prototype only)

Inside each directed Hausdorff pass during serial merge, remember the last full query's center, nearest sample and tenth-neighbor distance. In exact arithmetic, displacement strictly below `(r10 - r1) / 2` keeps that nearest sample ahead of every sample outside the old ten. It need not stay *nearest*. Shrink the gap by a floating-point margin; decline tied endpoints and short result sets. Evaluate the witness face with the reference scorer. Skip only at `cmax >= 1e-14` and face distance `<= min(cmax, 10)` to preserve both early exit and nearest-sample fallback. On a miss, run the original search in its original order and refresh the anchor. Do not refresh on predicted hits in either replay or skip mode.

Count-only replay, one cold run per fixture. Every predicted witness belonged to the actual ten; **zero predicted skips changed the running maximum** (bit-for-bit). These counts cover merge only, not partition scoring or pair-distance queries.

| Fixture | Directed queries | Predicted skips | Share |
|---|---:|---:|---:|
| Repaired Menger | 9,333,276 | 1,223,559 | 13.11% |
| Teapot body | 678,922 | 71,010 | 10.46% |
| Repaired Voron | 44,803 | 1,060 | 2.37% |

Menger original-mesh samples querying the merged hull: `1,205,050 / 7,044,367` skipped (`17.11%`). Reverse: `18,509 / 2,288,909` (`0.81%`). Only `18,033` of all merge queries actually raised `cmax`; the remainder are not automatically safe to skip.

Timed the actual skip in a separate native `fast` build without replay counters, serial cold `ABBA BAAB` vs the experiment 55 cap-queue solver. Four samples per build. Menger median `23,023 → 22,648 ms` (`1.63%` lower); ranges `22,879–23,557` vs `22,404–22,777 ms`. Body `2,267 → 2,227 ms` and Voron `2,064 → 2,089 ms` with overlapping ranges. All 12 frozen fixtures exact with skips enabled. Standalone check: 10,000 KD queries including duplicates and translated coordinates, 8,820 certified members, no misses; also checked ties, short result sets, radius boundary, tiny `cmax`, NaN face distance and fallback cutoff. No warm or threaded speed claim.

Keep as a benchmark prototype. Next test the original-mesh-to-hull direction alone, without bookkeeping on the low-hit reverse pass. Before enabling in the solver, justify the rounding margin against the actual KD traversal and validate per-worker lifetime and more numeric boundary cases. Four timing samples on one machine do not establish a general gain.

Replay: in a disposable source copy containing `bench/probes/`, `git apply bench/probes/merge_knn_witness.patch`. Run serial native `fast` benchmark with `--cold-only --repeat 1` against frozen references. Stderr `merge_witness` fields: direction (`0` hull to mesh, `1` mesh to hull), queries, inside certificate radius, predicted skips, reference maximum updates, witness outside ten, predicted skips changing maximum, disabled anchors. For timing only, define `MERGE_WITNESS_SKIP` in the **staged** probe header and rebuild. `bench/probes/check_merge_knn_witness.cpp` is a standalone C++20 membership check. Raw local reports: `build/bench/perf/merge-knn-witness-57/`.

## 58 — Mesh-to-hull witness only (prototype)

Remove the witness and all its bookkeeping from the hull-to-mesh loop. Leave the mesh-to-hull loop and score order unchanged. In a disposable copy, apply experiment 57's patch, then `bench/probes/mesh_to_hull_only.patch`. Use the same replay and skip build instructions as experiment 57. Replay reproduced every mesh-to-hull counter on body, Voron, and Menger. No missing witnesses or changed running maxima. Retained `1,205,050 / 1,223,559` of the two-direction skips on Menger (`98.49%`). All 12 frozen fixtures exact with skips enabled.

Serial native `fast`, one cold solve per fixture per build per block. All six build permutations (`ABC BCA CAB CBA ACB BAC`); A = no skip (experiment 55), B = both directions (57), C = mesh-to-hull only. Six samples per build and fixture; all 54 timed outputs exact. Median ms:

| Fixture | No skip | Both directions | Mesh-to-hull only |
|---|---:|---:|---:|
| Repaired Menger | 23,205 | 22,566 | 22,458 |
| Teapot body | 2,271 | 2,235 | 2,212 |
| Repaired Voron | 2,082 | 2,076 | 2,062 |

On Menger, one direction took `3.22%` less time than no skip (faster in 5/6 blocks) and `0.48%` less than both directions (4/6). Ranges overlapped: A `22,980–23,394 ms`, B `22,199–23,250 ms`, C `21,736–23,541 ms`. No established speed advantage over two directions; prefer one direction for the simpler candidate. Body and Voron ranges also overlapped. Do not sum gains across brackets. Before production, validate the floating-point membership margin against the real KD traversal and check threaded behavior. Raw local reports and binary hashes: `build/bench/perf/merge-knn-mesh-to-hull-58/`.

## 59 — Check witness boundaries and std::thread workers

`check_witness_boundaries.cpp` compares each accepted sample against nanoflann's actual ordered ten and an exhaustive rank including ties. Test duplicate points, near-equal shells, skewed clusters, KD leaf sizes 1/10/32, translations, very small and large scales, and queries one representable coordinate either side of the radius. Native and baseline-target `-O3` each produced 10,368 anchors, 7,235 disabled, 61,367 accepted probes, 32,623 refused probes outside the radius; zero membership/rank mismatches. The triangle inequality establishes the gap in real arithmetic, **not** a general error bound for this implementation: KD pruning updates squared bounds along the path (`mindistsq + cut_dist - dst`), while experiment 57's `64 * epsilon * scale` does not depend on depth. Do not infer a production guarantee from stress tests.

Enable `WITH_STD_THREADS` only in staged builds; cap existing hardware concurrency with test-only `COACD_PROBE_THREADS`. Use relaxed atomic increments for Bullet's non-debug allocation/free counters in **all threaded variants**: original concurrent increments are not safe. Leave allocator hooks unchanged. Merge probe activation is thread-local: explicitly enter a probe scope on the initial matrix workers and on the caller. At 2 and 12 workers, aggregated counts matched the serial mesh-to-hull replay for all three tuning fixtures, including Menger's `1,205,050` skips; zero missing witnesses and score changes. No race sanitizer or OpenMP verification.

## 60 — Score refreshed merge rows in parallel (prototype)

The initial matrix was already parallel. On Menger, `6,007,873 / 7,044,367` mesh-to-hull queries still ran on the caller while updating rows after a merge. Collect close pairs in index order; assign each job its original matrix cell. Workers read geometry, own their scratch and reseed per pair. Score the last chunk on the caller to preserve its post-sampling RNG state. Join before matrix compaction and the next minimum selection. No parallel choice of merges. No scoring approximation required.

Single machine, native `fast`, cold C++ solve, five samples per variant and fixture. Each block included every variant; each build occupied each position once. A = serial baseline (55); B = 12-worker std backend; C = B + mesh-to-hull witness; D = C + parallel row updates; E = B + parallel row updates **without** witness. Compare E to B for scheduling alone. Median ms:

| Fixture | A serial | B threaded | C threaded + witness | D parallel rows + witness | E parallel rows only |
|---|---:|---:|---:|---:|---:|
| Repaired Menger | 22,938 | 13,233 | 12,731 | 7,863 | 8,051 |
| Teapot body | 2,241 | 1,389 | 1,367 | 1,010 | 1,032 |
| Repaired Voron | 2,047 | 1,623 | 1,636 | 1,595 | 1,588 |

Row scheduling alone reduced Menger cold median by **39.16%** and body by **25.68%** against the same threaded baseline, faster in all five blocks on both. Voron `2.17%` lower with overlapping ranges. `2.85×` on Menger vs serial includes backend parallelism; not an algorithm-only gain. Adding the witness to parallel rows was another `2.35%` lower on Menger, with no clear Voron win. All 75 timed reports exact. Both row variants separately passed all 12 frozen fixtures. Row-only Zig tests `16/16` steps. An independent row-only diagnostic compared every cost-matrix double bit and the serialized caller RNG before each selection against B: byte-identical for Menger (120 matrices, 341,320 cells) and Voron (3 matrices, 109 cells).

Worker-limit sweep on cold Menger, row-only, one run each: 1/2/4/6/12 workers `23.58 / 15.68 / 10.31 / 9.14 / 8.09 s`. Peak process working sets `169.6 / 179.3 / 181.4 / 182.7 / 178.4 MiB`; threaded baseline at 12 workers `176.3 MiB`. Sampled OS process peak during whole benchmark including qualification and grading, not scratch size or a worst-case budget. Fixed blocks spawn and join new workers per row. No persistent pool, default-mode change, batch-throughput claim, or production integration.

**Next:** prefer row scheduling without the witness for integration review. Keep serial default. Check small jobs, concurrent-call thread/memory budgets and worker-launch failure handling before exposing a production worker limit. Fresh 12-worker row-only phase diagnostic: Menger partition `4.27 s` vs merge `2.91 s`; Voron `1.38 s` vs `0.020 s`. The first two partition rounds used only one and two input parts: combined `1.47 s` on Menger and `0.81 s` on Voron. Profile those underfilled rounds before changing search order or adding nested workers.

Replay on a disposable copy of the cap-queue source (55). Apply `bench/probes/std_thread_test.patch` for B; add `parallel_merge_rows.patch` for E. For C/D, apply **only the `src/hausdorff.h` hunks** of experiment 57's patch, then `mesh_to_hull_only.patch`. Apply `merge_initial_witness_scopes.patch` for C or `merge_row_witness_scopes.patch` for D. Use the staged `MERGE_WITNESS_SKIP` define for timing only. For matrix comparison, separately apply `merge_matrix_replay.patch` to B and E; compare stderr for one cold solve, not timings. Runtime logs, exact references, binary hashes, worker-limit measurements and frontier scope patch: `build/bench/perf/merge-knn-workers-59/` (private holdouts remain local).

## 61 — Single-thread SIMD across leaf candidates (defer)

Serial native `fast` only, no witness or std workers. A = unchanged scoring tree; B = pack x/y/z arrays in KD leaf visitation order after each Hausdorff tree build, scalar checks; C = same layout, four 64-bit distance checks per AVX iteration. Lane `j` is **candidate point `i+j`**, not coordinate `j` of one vector. Broadcast query coordinates, accumulate x/y/z in each lane, compare four distances, then feed qualifying lanes to the ordered result set in ascending order. Scalar tail. No changes to tree traversal, tie policy or pair-distance scoring. Packing needs 24 bytes per target sample per tree (capacity retained per worker); timed solves include that cost.

The compiled differential test kernel contained YMM `vsubpd`, `vfmadd*pd` and `vcmpltpd`. 84,000 KNN queries with duplicate points, short leaves, tails, different leaf sizes and result counts matched ordered IDs and squared-distance bits. Native serial cold, all six A/B/C permutations, one solve per fixture per build per block. All 54 case reports exact. Median ms:

| Fixture | Original | Packed scalar | Four-check SIMD |
|---|---:|---:|---:|
| Repaired Menger | 22,853 | 22,409 | 22,767 |
| Teapot body | 2,230 | 2,207 | 2,241 |
| Repaired Voron | 2,029 | 2,029 | 2,030 |

On Menger, SIMD lost to the **same-layout scalar** in all six blocks (median `1.60%` slower). Original vs SIMD split 3/6 with overlapping ranges; no whole-solve speed win. Defer this leaf kernel, not SIMD in general. This did not test batching independent queries or cuts across lanes. Future SIMD trials must say what independent check each lane performs, measure tails and downstream scalar work, and isolate layout from arithmetic.

Replay in a disposable source copy with `bench/probes/packed_leaf_metric.patch` applied. B uses the default staged probe header; define `COACD_LEAF_AVX` in that header for C on an AVX target. Build `check_packed_leaf.cpp` in the overlay for the ordered differential. Reports and emitted assembly: `build/bench/perf/serial-leaf-simd-61/`.

## 62 — Audit allocation sites (in progress)

[Source owners, measured CDT sites, scope totals and replay](allocation-audit.md). Cold repaired Menger: 29,582,123 ordinary `new`/`new[]` requests; the inside-triangle insertion stack accounted for 8,928,740 requests and 18.32 GB cumulative payload. Super-triangle removal accounted for 14,056,633 requests across multiple sites. This probe does not count all allocator families or measure peak live memory. No solver optimization applied.

## 63 — Read cap triangles without finalizing unused topology

`Clip` only consumes ordered triangle vertex triples, not finalized neighbor IDs, constraints or vertices. Use CDT's `touchesSuperTriangle` predicate, stable traversal, and `nSuperTriangleVertices` offset directly. No CDT fork, new storage, or changed edge insertion. Removed unused projection bounds and unreachable vertex reconstruction. [Per-container before/after counts](allocation-audit.md#cdt-finalization-removed-work).

All 12 frozen fixtures exact. A differential replay of 1,171 clips matched ordered geometry, plane state and cut area. Zig tests `16/16`. Native serial cold BAAB, two samples per build, no concurrent project build. Milliseconds:

| Fixture | Original median (range) | Direct median (range) |
|---|---:|---:|
| Menger | 22,150 (22,117–22,183) | 21,159 (21,072–21,246) |
| Teapot body | 2,214 (2,180–2,248) | 2,076 (2,029–2,122) |
| Voron | 1,976 (1,966–1,986) | 1,908 (1,841–1,975) |

An earlier ABBA overlapped a cross-build; Menger medians were 22,690 vs 24,276 ms, body 2,184 vs 2,308 ms, Voron 1,982 vs 2,159 ms. Do not pool those observations. The uncontended bracket favors the cleanup on Menger and body; Voron ranges overlap. Keep for verified work removal. No warm, thread, peak-memory or general speed claim. Local reports: `build/bench/perf/cap-direct-output-63/`.

## 64 — Pair missing releases in the owned KD pool and legacy C result

[Source paths, failure cases and replay](allocation-audit.md#two-broken-release-pairs). These are ownership fixes, not speed optimizations. The ELF pool probe reproduced the missing frees and confirmed reset, destructor and borrowed-arena behavior. The static legacy C export probe reproduced the descriptor leak and verified the fixed release plus three partial-output failure points. Combined checkpoint: all 12 frozen fixtures exact; native Zig tests `18/18` steps. No timing attributed to these fixes.

## 65 — Flatten cut-path refinement

Baseline `4218762`. Replace parallel score/mesh lists and per-step survivor copies with one vector of `{mesh, score}` per ternary search. Reserve at most `path.size() + 1` descriptors once; one-step paths need no list. Erase the split parent in order and move child buffers. This is not experiment 38's shared search-part pool: no added worker backing or borrowed mesh slots. Collapse three axis-specific loops into one. Preserve first-split ties, the later **last score above the prior total** rule, reversed path indexing, and first/second probe order.

Cold diagnostic, ordinary `new`/`new[]` removed per solve: **47,638 requests / 965,725,416 B** on Menger, **11,715 / 69,054,024 B** on body, **3,463 / 143,876,952 B** on Voron. Only the refinement counter changed. Counts include successful requests; bytes are cumulative, not peak. [Constraint and residual attribution](allocation-audit.md#constraint-insertion-and-refinement).

Uninstrumented serial cold ABBA, two solves per build. Median ms (range), original vs candidate: Menger `19,799 (19,724–19,874)` vs `19,785 (19,721–19,849)`; body `1,931 (1,923–1,939)` vs `1,919 (1,916–1,922)`; Voron `1,734 (1,727–1,740)` vs `1,739 (1,739–1,740)`. No general latency win. Keep for fewer allocations, less copying and a simpler search loop.

All 12 frozen fixtures exact. The [private-helper differential](probes/check_refinement.cpp) matched all 189 records at depths 0–6 on three axes, including tangent and missed cuts: score bits, first plane, path planes, refined plane and next RNG draw. Compile with the same native flags and solver library twice: make baseline `mcts.cpp` first on the include path and define `COACD_BASELINE_REFINEMENT`; use current `src` without the define for the candidate. Compare stdout. Zig tests `18/18` steps. Local reports: `build/bench/perf/refinement-frontier-65/`.

## 66 — Triangle-side bits for fixed edges (prototype)

CoACD uses a single batch of vertices followed by `insertEdges` with `TryResolve`, then reads raw triangles. Replace fixed-edge membership on that path with a contiguous byte per triangle, using bits 0–2 for its sides. Allocate after vertex insertion, grow on splits, mark both adjacent triangles. Reuse the triangle ID from the existing-edge search. Rebuild rewritten flip/split slots from surviving neighbors. Save marked endpoint pairs before recycling cavity slots and restore them after retriangulation. Duplicate counts and split-to-original mappings still use CDT's existing structures. No production solver or submodule change. This mode **does not** maintain the exposed `fixedEdges` set for other CDT callers, conforming insertion, or finalization.

Menger cold ordinary allocations: **15,477,852 → 10,829,558** (4,648,294 requests and 202,258,871 cumulative bytes removed). Body: 510,771 fewer; Voron: 474,932 fewer. Not peak memory. A separate trace at `5fcd1da` timed Menger constraint insertion at 327 ms of 20.26 s. Sampling about 1/32 of fixed-set inserts and subtracting empty timer-pair overhead estimated 151 ms (~0.75% of cold). This is not the cost of all reads/frees or a prediction of speedup.

Native serial cold A=original, B=mask. Initial BAAB medians A/B (ms): body 1,944/1,942, Menger 19,902/19,843, Voron 1,754/1,778. Initial run overlapped some test compilation. Separate uncontended ABBA medians and ranges:

| Fixture | Original | Side mask |
|---|---:|---:|
| Body | 1,906 (1,897–1,914) | 1,897 (1,894–1,900) |
| Menger | 19,606 (19,568–19,645) | 19,407 (19,399–19,416) |
| Voron | 1,720 (1,711–1,729) | 1,736 (1,735–1,736) |

Two samples per build per bracket. All 24 timed case outputs exact; all 12 frozen fixtures exact. Staged Zig tests passed `18/18` steps. Independent [per-insert comparison](probes/check_triangle_side_masks.cpp) ran reference and mask modes side by side, checked both copies of every protected edge, ordered triangles and neighbors, vertex-coordinate bits, overlap counts and split mappings. 64 deterministic trials, 1,018 matching insertion states, 899 new intersection vertices, two matching CDT errors. A longer stress run stalled inside the **reference** insertion on trial 70; the 64-trial result is not a general robustness guarantee.

**Decision: park the side mask; keep the replay.** Cold Menger removed 4,648,294 allocation requests. In the uncontended bracket, Menger was about 1% faster and Voron about 1% slower. Neither timing change justifies maintaining a CDT fork on its own. Revisit the mask if a dependency review finds that CoACD needs only a small enough subset of CDT to justify a dedicated cap triangulator. Apply `bench/probes/triangle_side_masks.patch` with `patch --binary -p1` in a disposable copy of `5fcd1da` including pinned CDT `ec03b30`; the patch uses exact baseline line offsets. Build `zig build bench --release=fast`. Compile the differential with `zig c++ -std=c++20 -O2 -I3rd/cdt/CDT/include bench/probes/check_triangle_side_masks.cpp -o check_masks`. Diagnostic counts used only the `bench/mesh_bench.cpp` and `public/coacd.cpp` hooks from `allocation_scope.patch`. Local reports: `build/bench/perf/triangle-side-mask-66/` and `fixed-edge-time-65/` under the same parent.

## 67 — Measure local container construction and fill

[Per-call allocation evidence and replay](allocation-audit.md#local-containers-construction-vs-fill). CDT's two local insertion stacks allocated on their initial pushes, not their empty constructors, in every exercised call on this native build. Clip's PMR containers issued millions of logical requests with no upstream spills on the three audited cold fixtures. [Dependency footprint and recommended boundary changes](dependency-footprint.md). No production change or timing claim.

## 68 — Strip unused dependency paths and merge data

Baseline solver `5fcd1da`, native serial Zig fast. Remove nanoflann dynamic/Eigen trees, radius queries, serialization and unused metrics; keep the static build and ordered KNN search. Remove QuickHull double instantiation, raw-pointer and half-edge output APIs; retain its float vector output for the reuse oracle. Include CDT triangulation directly (8 headers in the native dependency trace, previously 11); no pinned CDT files or geometry predicates changed. Move the Sobol recurrence to a test-only reference with its first two dimension tables and original notices. Production sampling is unchanged.

`MergeCH` reserves the combined point count, appends both point ranges in their original order and builds no faces. Both `ComputeBOX` and the unshrunk Bullet hull read only points. Bullet borrows the input across both `compute` calls; only its own quantized points are sorted. Remove face shifting, rational shifted vertices and their per-edge/per-vertex bookkeeping. Keep quantization, hull construction and face-ring emission order. Repair the CLI's pre-existing call to the old `Compute` signature; it now moves the model after saving the remesh.

**Boundary check:** [merge probe](probes/check_merge_points.cpp), 128 generated cases per mode. Empty sides, duplicates, collinear, coplanar and 3D inputs. Compare ordered coordinate bits and triangle indices across baseline, points-only merge linked to baseline Bullet, and full change: all 256 outputs identical in all three builds. Ordinary `operator new` counts and cumulative requested bytes during `MergeCH` only:

| Mode | Baseline | Points-only merge | Full change |
|---|---:|---:|---:|
| Box | 1,767 / 602,088 B | 1,270 / 288,036 B | 1,270 / 288,036 B |
| Hull | 1,679 / 1,025,304 B | 1,182 / 711,252 B | 928 / 321,108 B |

The second hull delta is two point-vector allocations per nonempty merge (127 cases). Counts exclude aligned Bullet pool blocks, are not whole-solve counts and do not measure peak memory. For replay, compile the probe against each tree's headers and native static archive. For the middle column only, compile the candidate `MergeCH` function against baseline headers under a distinct name; call that function from the probe linked with the baseline archive.

**Cold latency:** uninstrumented serial ABBA, two solves per build per fixture, no concurrent validation or builds during timing. Median ms (range), baseline vs full change: Menger `20,012 (19,988–20,036)` vs `19,985 (19,939–20,031)`; Voron `1,745 (1,743–1,747)` vs `1,744 (1,740–1,747)`; body `1,948 (1,943–1,954)` vs `1,937 (1,935–1,939)`. Menger and Voron ranges overlap. No general latency claim.

**Shipping and correctness:** Windows static archive `1,286,572 → 900,986 B`; DLL `983,040 → 820,224 B`. Installed headers identical and all 14 DLL export names unchanged. Unsupported internal static symbols intentionally removed. All 12 frozen fixtures and all 12 timed case outputs exact. Native install `12/12`, tests `18/18`; CLI tetrahedron smoke produced four OBJ faces and a VRML file. Local artifacts: `build/bench/perf/dependency-strip-68/`. These results do not cover optional third-party preprocessing or other platforms.

## 71 — Remove unread clip, merge and decimation work

Baseline `37ff909`. All four `Clip` callers use success, side meshes and the updated plane; none reads cap area. Removed the area output, its sentinel and one `Area` call per emitted cap triangle. Kept triangle order, bounds and the three-point plane used by cached cuts. All six `ComputeAPX` calls requested box or Bullet output; removed the unreachable QuickHull dispatch there. MCTS still calls QuickHull directly.

The sole `MergeConvexHulls` caller ignored maximum accepted cost. Removed that reduction and unused epsilon, not the cost matrix or threshold checks. Decimation scores edges by length only: removed inactive volume-cost code, unused inputs and an empty vector. Extrusion no longer copies an unread hull before its inner loop; kept both working copies, including for `i == j`.

Windows native install `12/12`, Debug and fast tests `18/18` each. All 12 frozen fixtures exact, installed headers identical, 14 DLL export names unchanged. CLI cube with decimation to six vertices and extrusion enabled: baseline and candidate OBJ bytes matched in hull and box modes (six and eight output vertices respectively). Reindexed 29 TUs: 1,036 symbols, 910 distinct direct-call edges. Net 56 fewer physical lines in `src/`. No third-party change or latency measurement.

## 72 — Narrow internal sampling and score inputs

Baseline `19e5a14`. Both `ExtractPointSet` calls passed base `1` and disabled face filtering. Removed the inactive filter and unit division, unused seed argument, and unused scoring epsilon and flag. Kept explicit RNG seeding in the solver and per-triangle random draws in the sampler. Kept area weighting, draw order and minimum resolution of 1,000 for nonzero requests.

40 generated sampler comparisons matched ordered coordinates, face IDs and full final RNG state. Coverage includes empty input, zero resolution, fewer samples than faces, and meshes above the resolution floor. All 12 frozen fixtures exact. Native install `12/12`, fast and Debug tests `18/18` each, installed headers and 14 DLL export names unchanged. 29 indexed TUs, 1,036 symbols and 908 direct edges. No timing claim.

## Next checks

- See [remaining experiments](perf-backlog.md). Reserve-and-commit prototype is detached and unvalidated; reconsider latency priorities before continuing it.
