---
"id": "01a27c88-dfb4-7a35-a7d9-9666fe58e539"
"name": "compare-arena-quickhull-with-vendor"
"created_at": "2026-12-16T01:47:54.676Z"
"desc": "Isolate and benchmark a plain-C fixed-arena QuickHull port against the ordered float oracle."
"tags": []
"status": "done"
"priority": 0
---
## Outcome

Isolate a plain-C fixed-arena QuickHull port and compare it with vendored QuickHull before changing the solver. Keep the trial algorithm, float arithmetic, and ordered output.

## Technical contract

- Borrow one aligned span per call. No allocation or growth callbacks in the kernel. On scratch or output exhaustion return `DEPS_OUT_OF_MEMORY` without publishing output. Caller may retry with different backing.
- Keep simplex selection, horizon order, LIFO topology slot reuse, FIFO face queue, conflict assignment, output order, and decline behavior. Replace per-face owning vectors with ordered per-point links and recycle freed topology slots in place.
- Link the prototype into tests and benches only. Keep production QuickHull, local final hull, CDT, and public APIs unchanged. `build-quickhull-storage-comparison` builds the same solver twice, substituting only the private trial storage adapter in the comparison binary. Prepare once, then emit directly into the final vectors.

## Acceptance

- Compare output bytes and status against the existing float adapter on small, degenerate, duplicate-heavy, planar, volume, and shell inputs. Check exact/short scratch, output prefix and exhaustion, recovery, and no kernel heap symbols.
- Compare existing reused workspace against reused fixed scratch in interleaved isolated timing rounds. Report median/range and scratch required separately from reserved backing. Do not claim a solver gain from synthetic inputs.
- Measure clean cold runs with the same fixtures and arguments in fresh processes, interleaved by variant. Require identical ordered hull hashes. Keep wall time, process CPU, and peak memory separate.

## Checks

- Isolated port: 520 lines of strict C99. Fuse point packing with extreme selection. Replace per-face owning vectors with one next link per input point. Reuse LIFO face/edge slots and the DFS stack for extrusion edges. The float oracle can exceed `2N` triangles on near-collinear input; available scratch, not an assumed Euler bound, caps topology.
- 4,108 ordered comparisons and capacity/recovery checks passed in Windows Debug and ReleaseFast and Linux x86-64 ReleaseFast. Same-platform decline counts: seven Windows, one Linux. ReleaseFast Windows suite 37/37, experimental suite 39/39, install 13/13. No prototype symbol in installed static, shared, or CLI artifacts. Optimized C IR imports no heap functions.
- Final Windows shadow run: 60,462 byte-exact adapter calls across teapot body, repaired Menger, and repaired Voronoi. 85,261,158 input rows, largest call 48,224. Peak minimum scratch 815,884 B from 1 MiB reserved; zero retries or declines. All three final hull hashes matched frozen references. Shadow timings are diagnostic, not a cold latency comparison.
- Reuse the DFS stack for new side edges: 148 to 128 B per face slot on x86-64. Shell-2048 minimum scratch: 636,620 to 555,020 B. Includes input packing and conflict links. Not process memory.
- Two ReleaseFast timing runs, seven interleaved rounds per synthetic fixture. Port median lower on all 12 cases in both runs; ratios 1.15–2.66×. Volume-2048: 2.07–2.39×, shell-2048: 1.43–1.47×. Initial pre-pruning run lost on thin-512 (0.83×); later median ratios varied 1.15–2.32× there. No cold solver speedup established. TSV and staged shadow: `build/bench/quickhull-arena/`.

### Benchmark-only solver comparison

- Source comment states the original QuickHull sequence and the changed storage approach: caller-owned arena slices, ordered point links, and an index-based FIFO replace owning vectors and the deque. No replacement algorithm.
- Split prepare and emit so exact output capacity grows outside the kernel without a second build or output staging. Benchmark adapter retains a lazy 1 MiB slab and uses temporary storage for larger retries. Production selection unchanged. Link records confirm the vendor QuickHull object is present only in the vendor comparison binary.
- Windows Debug/ReleaseFast and Linux ReleaseFast direct checks pass (4,108 cases each). Windows full suite 37/37. Twelve fresh-process cold runs match frozen hull hashes. Five public full-reference cases, ten collision probes, and four private cold cases pass.
- Windows ReleaseFast vendor/arena ABBA cold wall: teapot 5.231–5.388 / 4.706–4.751 s; Voronoi 4.954–5.384 / 4.438–4.514 s; Menger 27.152–53.309 / 38.685–47.689 s. Median wall time fell 10.9% and 13.4% on teapot and Voronoi. Menger wall ranges overlap; no repeatable gain there.
- Corresponding process CPU ranges: teapot 2.906–3.094 / 2.641–2.750 s; Voronoi 3.203–3.359 / 2.484–2.641 s; Menger 26.500–30.750 / 26.938–27.641 s. Menger peak working set 181.43–181.91 / 180.75–181.34 MiB; peak private commit 236.77–237.56 / 237.02–237.29 MiB. These are process peaks, not slab payload. Logs: `build/bench/quickhull-arena/solver-ab/`.
- Isolated real-input replay remains useful for further storage tuning; current real-input timing measures whole solves only.

### Shared phase storage

- One edge work slice holds pending visits and horizon edges from opposite ends. Reuse the expired visit space for side edges. After construction, reuse face build state for DFS parents/cursors and ordered triangles; reuse edge work for vertex order. Emit reads only ordered indices and rounded coordinates. Keep horizon tie order and float predicates unchanged.
- Topology reservation 128 to 116 B per face slot on x86-64. Prepared header 120 to 48 B. Shell-2048 minimum arena 555,140 to 506,108 B (8.8% lower) versus the preceding prepare/emit layout. No heap calls in optimized C IR. Guard bytes after the exact scratch span stay unchanged.
- Windows ReleaseFast suite 37/37, Debug and Linux direct tests pass. Five full-reference cases, ten probes, four private cold outputs, and repaired Menger exact. Teapot and Voronoi old/compact arena comparisons also match frozen ordered hull output.
- Same-process timings: 18 rounds over all six orders of original, output-only, and compact layouts. Compact beat the original median paired time on six of 12 synthetic cases; no general microbenchmark gain. Teapot cold ABBA wall 4.040–4.193 to 3.895–3.949 s, CPU 2.688–2.734 to 2.484–2.500 s. Voronoi wall and CPU ranges overlap. Menger checked for exactness, not repeated performance. Evidence: `build/bench/quickhull-arena/output-layout/`.
- Next optimization candidate: measure point-to-face assignment and horizon scan work on real trial batches before touching either loop. Keep production selection unchanged.

### Real-workload batch

- Tested `b5c3be1` on the qualified Voron drive frame and four qualified private workload derivatives. Windows ReleaseFast `znver4`, cold-only, serial. Twenty fresh processes total, two per backend per mesh in alternating ABBA/BAAB order. No synthetic controls or allocation counters.
- All 20 runs matched frozen ordered hull hashes. Both arena wall samples beat both vendor samples on each mesh. No separate collision-quality claim from this cold-only batch.
- Voron drive frame (34,060 triangles): vendor/arena cold wall 2.516–2.542 / 2.076–2.083 s, median 17.8% lower. Process CPU 2.578–2.594 / 2.172–2.172 s, median 16.0% lower. Median working set and private commit each changed by less than 1% on this fixture.
- Raw runs, private timings, and hashes remain in ignored `build/bench/quickhull-arena/real-workloads-b5c3be1/`. Comparison accepted; production adoption is a separate change.
