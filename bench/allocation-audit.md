# Allocation-site audit

Target: production sources at `8baa9db`, single-threaded native `fast`, not the packed-leaf or threaded prototypes. Separate source candidates, confirmed allocation owners, and runtime requests. An arena request, a spill, an upstream heap call, and peak live bytes are different measures.

## First measured sites

Count successful **ordinary global C++ `new`/`new[]`** during one cold C++ `RunDecomposition`, including preparation inside that call. Each request is charged to its innermost instrumented scope. No standalone qualification, grading or file IO. All three frozen outputs exact. Results do **not** include direct C allocation, over-aligned new, or individual requests satisfied inside an arena. Bytes are cumulative requested payload, not peak memory. Do not use diagnostic times for speed claims.

| Site or remaining scope | Teapot body requests | Repaired Voron requests | Repaired Menger requests | Menger requested bytes |
|---|---:|---:|---:|---:|
| [Inside-triangle return stack](../3rd/cdt/CDT/include/Triangulation.hpp#L1302), construction and pushes | 963,196 | 929,396 | 8,928,740 | 18,321,774,480 |
| [On-edge return stack](../3rd/cdt/CDT/include/Triangulation.hpp#L1355), construction and pushes | 0 | 0 | 72,862 | 149,512,824 |
| [Locator node vector reserve](../3rd/cdt/CDT/include/KDTree.h#L66) | 11,888 | 3,114 | 48,430 | 6,199,040 |
| CDT constructor outside locator reserve | 11,888 | 3,114 | 48,430 | 44,168,160 |
| Remaining vertex insertion | 41,608 | 10,899 | 169,505 | 476,115,476 |
| `ensureDelaunayByEdgeFlips` after obtaining the stack | 0 | 0 | 0 | 0 |
| Constraint insertion outside nested counters | 545,697 | 478,152 | 4,765,804 | 214,798,960 |
| [Super-triangle removal and remapping](../3rd/cdt/CDT/include/Triangulation.hpp#L88) | 1,573,811 | 1,428,050 | 14,056,633 | 635,037,288 |
| Rest of solve | 183,748 | 283,352 | 1,491,719 | 5,589,412,428 |
| **Total** | **3,331,836** | **3,136,077** | **29,582,123** | **25,437,018,656** |

The two return stacks use `std::stack<TriInd>` with default deque backing. Their lifetime is one insertion, not the whole triangulation. Do not infer a latency win solely from the request volume: [experiment 32](perf-experiments.md#32--inline-cdt-flip-stack-deferred) already tested a smaller stack representation.

## CDT finalization: removed work

One cold solve each. Requests include hash nodes and buckets; they are not element counts. Each column sums to the original super-triangle scope above.

| Container and purpose | Teapot body | Repaired Voron | Repaired Menger |
|---|---:|---:|---:|
| `toErase`: triangles touching a synthetic vertex | 164,352 | 54,230 | 668,434 |
| `triIndMap`: surviving triangle indices for neighbor remapping | 870,076 | 897,326 | 8,655,792 |
| `updatedFixedEdges` and assignment back to `fixedEdges` | 516,732 | 476,492 | 4,672,869 |
| `updatedOverlapCount` and assignment | 22,651 | 2 | 59,538 |
| `updatedPieceToOriginals` and assignment | 0 | 0 | 0 |

`Clip` discards CDT after reading its triangle vertex triples. Read those triples in CDT order and use CDT's own synthetic-vertex predicate instead of building finalized neighbors and edge maps. Keep split-vertex indices: the existing outlier filter rejects triangles outside the original border range. The old inverse-projection loop never ran: projected point count equaled `border.size()`.

Measured after cleanup: **1,758,025 / 1,708,027 / 15,525,490** ordinary requests (body / Voron / Menger). All five finalization counters went to zero; all other scopes retained their request and byte totals. Menger removed 47.52% of requests but only 2.50% of cumulative bytes. [Native timing and exact checks](perf-experiments.md#63--read-cap-triangles-without-finalizing-unused-topology).

## Constraint insertion and refinement

At `4218762`, split the remaining CDT constraint requests by innermost instrumented scope. These counts did not change with the refinement cleanup.

| Scope | Teapot body | Repaired Voron | Repaired Menger |
|---|---:|---:|---:|
| `fixedEdges.insert(edge)` | 516,732 | 476,492 | 4,672,869 |
| `++overlapCount[edge]` on duplicate insert | 22,651 | 2 | 59,538 |
| Cavity processing outside nested counters | 344 | 94 | 8,527 |
| Remaining constraint insertion | 5,970 | 1,564 | 24,870 |

`fixedEdges.insert` accounts for 98.05% of Menger constraint requests, not 98.05% of solve time. Unlike the discarded finalization map, this set is queried during triangulation and edge flips. Any flat replacement must preserve membership, deletion, duplicate/overlap handling and split-edge behavior. The two insertion stacks still requested 18.47 GB combined; the earlier inline-stack experiment had overlapping timing ranges.

Of the previous 5.59 GB Menger `other` total, 3.61 GB fell inside refinement but outside its nested instrumented scopes. [Flattening the scored-part list](perf-experiments.md#65--flatten-cut-path-refinement) reduced that to 2.65 GB. The remaining `other` scope accounts for 1.98 GB. Separate clip outputs, hull outputs and merge temporaries before choosing the next backing store. These are cumulative requests, not peak memory.

## Local containers: construction vs fill

Experiment 67, native serial Zig/libc++, `5fcd1da` (production CDT, **not** the side-mask prototype). One cold solve each on teapot body, repaired Voron and repaired Menger; all exact. Count calls with at least one successful ordinary `new`/`new[]` separately from total requests. Menger results:

| Operation | Calls | Calls allocating | Requests | Requested bytes |
|---|---:|---:|---:|---:|
| Construct empty inside-triangle `std::stack<TriInd>` | 4,464,370 | 0 | 0 | 0 |
| First three pushes into that stack (as a group) | 4,464,370 | 4,464,370 | 8,928,740 | 18,321,774,480 |
| Construct empty on-edge stack | 36,431 | 0 | 0 | 0 |
| First four pushes into that stack (as a group) | 36,431 | 36,431 | 72,862 | 149,512,824 |
| Construct local `Model merge` with empty vectors | 934 | 0 | 0 | 0 |
| Append both hull point ranges | 934 | 934 | 1,868 | 4,278,144 |
| Build merged triangle list | 934 | 934 | 2,290 | 5,835,552 |
| `Recover(bbox)` with a by-value six-double vector | 8 | 8 | 8 | 384 |

The same empty-vs-fill distinction held for all exercised sites on body and Voron. Neither fixture exercised the on-edge insertion stack. Direct clip-resource counters (logical requests into the worker buffer / upstream requests): body **2,189,849 / 0**, Voron **1,945,413 / 0**, Menger **19,359,524 / 0**. Menger's logical payload was 3.11 GB cumulative; no spill does not mean the 2 MiB worker backing was free.

Control from the side-mask test: a local `std::vector<CDT::V2d<double>> points{{0,0},{8,0},{8,8},{0,8}}` had a 24-byte descriptor, size/capacity 4, one **64-byte** ordinary request. A fixed `std::array` needs no element allocation, but this fixture subsequently appends points. Do not classify a container by local scope alone. For Boost, the native CDT translation unit did not include it; conditional Boost paths remain unmeasured.

Replay: apply `bench/probes/container_calls.patch` **alone** to a disposable production tree containing `allocation_scope.h` and `container_calls.h`. Build serial `fast`; run one cold solve per process. `container` rows: site, calls, calls allocating, requests, bytes. `clip_resource` rows: backing, requests, bytes. All ordinary totals matched the experiment 65 candidate. Only the listed sites were split; this is not an exhaustive negative finding for all containers. Raw reports: `build/bench/perf/local-container-calls-67/`.

## Two broken release pairs

- **Owned KD blocks:** `PooledAllocator::malloc` wrote the previous block pointer but never set `base` to the new block. `free_all()` therefore walked an empty list. Restore the list head. ELF malloc/free probe (`git show b270f7a:bench/probes/check_pool_release.cpp`): two owned blocks, explicit reset twice, third block, destructor. Before: 3 allocations / 0 releases. After: 3 / 3. Borrowed arena: 0 / 0 direct C calls. Build on an ELF target with `zig c++ -std=c++20 -O1 -fno-builtin-malloc -fno-builtin-free -Wl,--wrap=malloc,--wrap=free -Isrc bench/probes/check_pool_release.cpp -o check_pool_release`. The production score trees borrow an arena; do not attribute this leak to cold solve timings.
- **Legacy mesh descriptors:** `CoACD_freeMeshArray` nulled its local pointer before `delete[]`, leaking one descriptor array per result. Delete the children then the descriptors. Value-initialize descriptors during export so a packing allocation failure can clean up partial output and rethrow the original exception. No change to signatures or caller ownership. [Static-link regression](../tests/check_legacy_mesh_release.cpp): one live array after normal release before the fix; zero after, including when any of three packing allocations fails. Included in `zig build test --release=fast`.

## Other owners to trace

- **Prepare / solve entry:** [model load](../src/model_obj.cpp#L396) takes vectors by value; lvalue callers can copy the whole mesh. [BVH construction](../src/bvh.cpp#L14) sizes nodes and centroids. Preparation also builds an edge vector. Track caller copies separately from retained prepared geometry.
- **Clip:** [worker backing and per-cut containers](../src/clip.cpp#L362). Border/cap vectors, node-based maps and flat queue share the clip resource. [Overflow path](../src/clip.cpp#L30) uses `new_delete_resource`; output meshes and CDT's ordinary containers live outside it.
- **Search / merge:** [MCTS workspace](../src/mcts.h#L49) retains vectors across searches. [Refinement](../src/mcts.cpp#L8) uses one flat scored-part list per ternary search. Child meshes and hull outputs still own their buffers. [Merge matrix](../src/process.cpp#L259) owns one score per candidate pair; combined mesh and hull temporaries own point/index arrays per evaluated pair. Inspect assignments, not just container declarations.
- **Hull:** [QuickHull point-list pool miss](../src/quickhull/Structs/Pool.hpp#L59) allocates a vector object; its element backing grows separately. The historical Bullet path (`8baa9db:src/btConvexHull/btConvexHullComputer.cpp:668`) allocates aligned pool slabs. Each new slab has an aligned descriptor and aligned element storage. Pool reset rewinds slot use; pool destruction walks the slab list and frees both allocations. `btAlignedObjectArray::reserve` also allocates new backing and releases the old if owned. Placement new into an existing slot does not itself allocate. The allocator dispatch (`8baa9db:src/btConvexHull/btAlignedAllocator.cpp:41`) pairs `_aligned_malloc` with `_aligned_free`, `memalign` with `free`, or an adjusted pointer with the original allocator's free. Custom hooks can replace the defaults. Counts by dispatch path remain unmeasured here.
- **Scoring:** [worker samples and index backing](../src/cost.h#L22); [KD block allocation](../src/nanoflann.hpp#L774) uses the query arena or `malloc` on the default path. Count backing growth, upstream overflow and logical blocks separately. A generic template containing `new` does not establish a live call site.
- **C boundary:** [C99 create and clone](../public/coacd_c.cpp#L212) allocate contexts; clone also copies prepared geometry. Destroy releases it. Caller-owned result buffers do not eliminate solve temporaries. [Legacy C output](../public/coacd.cpp#L241) allocates descriptors and two arrays per mesh, released by `CoACD_freeMeshArray`. Neither path is covered by these C++ cold counts. The legacy descriptor release fix is tested separately above.
- **Boost:** CDT's [compatibility aliases](../3rd/cdt/CDT/include/CDTUtils.h#L54) select standard containers on the C++20 benchmark path. Keep conditional Boost paths in source coverage, not in native heap totals without evidence.

## Replay and coverage gaps

- `python scripts/list-allocation-sites.py > build/bench/allocation-candidates.tsv` (Python 3.10+). Review file/line/tag/source for the CLI, `src`, `public`, and CDT library headers. On this snapshot: 864 candidate lines in 46 files with matches. This lexical pass includes declarations and inactive variants; it misses some overloads, aliases, map subscripts, implicit copies and hidden library allocations. **Not an exhaustive list of actual heap sites.**
- For current counts, copy the production tree including `bench/probes` and the pinned CDT sources into a disposable directory. Apply `bench/probes/allocation_scope.patch` there with `patch --binary -p1`. For experiment 65 also apply `bench/probes/allocation_refinement_scopes.patch` and use its matching `allocation_scope.h` on both builds. Build the serial `fast` benchmark. To reproduce the pre-cleanup counts, use the tree and allocation probe at `694b278`; apply its `allocation_scope.patch`, then the newer `bench/probes/allocation_finalize_scopes.patch` for the per-container split. Run `--repeat 1 --cold-only`, one fixture per process, against frozen references. `ordinary_new` stderr fields: innermost scope, requests, cumulative bytes. Raw reports under `build/bench/perf/`: `alloc-sites-62/`, `cap-direct-output-63/`, `refinement-frontier-65/`.
- Remaining coverage: explicit/direct C and aligned allocators; PMR logical requests vs spills; allocation/free pairing and lifetimes; first-party lines inside `other`; ABI, warm-cache and exceptional paths. Record unexercised sites as such, not zero allocations in every mode.
