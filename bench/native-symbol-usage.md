# Native call and type audit

Indexed 29 C/C++ translation units before and after the purge based on `1f9015e`. Removed **2,294 net physical source lines** from `src/`. No installed header or pinned CDT file changed. No latency claim.

## Call graph

Selected direct calls from the post-purge index. Edges show possible calls, not execution order, frequency, or elapsed time. In particular, `ComputeAPX` selects one hull path per call.

```mermaid
graph TD
  CoACD --> RunDecomposition
  RunDecomposition --> PreprocessModel
  PreprocessModel --> IsManifold
  RunDecomposition --> Compute
  Compute --> FindMctsCut
  FindMctsCut --> Rollout
  Compute --> Clip
  Clip --> Triangulation
  Triangulation --> CDT_insertVertices[CDT::insertVertices]
  Triangulation --> CDT_insertEdges[CDT::insertEdges]
  Compute --> MergeConvexHulls
  MergeConvexHulls --> MeshDist
  MergeConvexHulls --> ComputeHCost
  MergeConvexHulls --> MergeCH
  MergeCH --> ComputeAPX
  ComputeAPX --> ComputeBOX
  ComputeAPX --> ComputeCH
  ComputeAPX --> ComputeVCH
  ComputeVCH --> Bullet[btConvexHullComputer::compute]
```

`calls.dot` contains the full **source-level direct-call index** (913 distinct resolved project-to-project/file-to-project edges). `compiled/*.ci` contains GCC's per-TU call graphs at `-O0`, including instantiated template calls and calls into library code. Neither graph alone proves that a function is reachable from a shipped entry point. Function references, including taking an address, are recorded separately from calls.

## Type usage

`type-uses.tsv` lists **type, containing function/type or file, and use location**. `usage.json` retains Clang USRs to distinguish overloads and equally named types. It records 4,110 distinct type-use sites, including field/variable/parameter declarations and explicit type, template and base references. Examples:

- `coacd::Model` crosses loading, clipping, scoring, hull generation and output recovery. Its definition is not a list of which methods each caller needs.
- `coacd::ScoreScratch` appears in the **live** `ComputeHCost` overload. The obsolete overload took a third `Model&` instead. A name-only call graph would merge the two and hide the unused branch.
- `coacd::HalfEdge` was unused. `quickhull::MeshBuilder::HalfEdge` is a different, live type and remains.

## Removed

- Old three-model cost overload and its exclusive volume, Hausdorff and two-mesh sampling helpers. Kept `MergeMesh` and `ComputeOverlapFace`: live merge and extrusion paths still use them.
- Unused triangle-box test and its axis tests, unused intersection-output overload, detached collinear-triangle routine and its private solver. Kept the triangle-triangle predicate used by manifold validation and its degenerate-input branches.
- Bullet vector serialization, four-component vector, unused scalar/128-bit helpers, general array operations and STL allocator facade. Arrays still request the same 16-byte alignment and release through the matching allocator; copying owned arrays is explicitly disabled.
- QuickHull OBJ writer, unused vector operations, unread diagnostics and obsolete hull copy/move routines. Kept the ordering oracle used by `check_quickhull_reuse`.
- Unused nanoflann pool statistics and accessors. Kept `allocatedMemory` because score-scratch backing reads it.

## Review boundary

`review.tsv` means **no inbound reference found by this source index**, not “delete.” There are 297 such symbols: 155 in pinned CDT, 106 under `src/`, 24 in tests/probes/bench, 11 under `public/`, and the CLI entry point. Examples of false positives: `ClipArena::do_allocate` is reached through PMR virtual dispatch; `PointCloud::kdtree_get_pt` is called from an instantiated KD-tree template. See `compiled/src_cost.cpp.ci` for the latter. Clang also recorded 1,046 unresolved call sites; these are sites, not 1,046 unused functions.

Keep public ABI/API roots, implicit construction and destruction, virtual overrides, callbacks, dependent template uses, and compile-time guards. Check each candidate against source, GCC graphs, current probes and historical patches at their original baselines. The index covers the native core, C/C++ public implementation, CLI, tests, benchmark and six standalone probes. It excludes OpenVDB/spdlog variants, system headers, the patched-CDT-only probe, and external clients. No fixture coverage or static result here proves all remaining source is necessary or removable.

## Reproduce

Linux x86-64, Python 3.9+, `libclang==18.1.1` in a tooling environment, GCC/G++ 11.5, initialized CDT submodule. No dependency added to production. From the repo root:

```sh
p=build/bench/perf/symbols-70
mkdir -p "$p"
python3 scripts/native-symbol-usage.py --out "$p/final" --gcc-graphs \
  --system-include "$(g++ -print-file-name=include)" > "$p/final.json"
```

Use a fresh `--out` directory. Omit `--gcc-graphs` for the Clang-only index. `usage.json` includes indexed TU paths, site schema, unresolved calls and review IDs. Graphs and detailed indexes stay under `build/`.

**Checks:** native Windows install `12/12`; Debug and fast tests `18/18` each; 12 frozen fixtures exact; 14 DLL export names unchanged. Repeated the [Linux cold coverage](cold-line-coverage.md) on the same eight inputs: all eight ordered output hashes matched their **Linux** pre-purge results. Physical lines `19,897 → 17,603`; mapped `4,929 → 4,835`; hit `3,755 → 3,727`. Line attribution changes with source edits; those deltas are not a timing measurement.
