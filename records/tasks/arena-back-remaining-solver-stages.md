---
"id": "01a2819e-5c65-7fde-8897-b87c9ee4a8d0"
"name": "arena-back-remaining-solver-stages"
"created_at": "2026-12-17T01:29:28.933Z"
"desc": "Isolate seven remaining solver stages, convert eligible storage and kernels in separate Herdr worktrees, then integrate and profile the exact combined solver."
"tags": []
"status": "doing"
"priority": 0
"depends_on": ["tasks/convert-clipping-to-explicit-scratch","tasks/convert-mcts-to-explicit-scratch","tasks/simplify-mesh-validation"]
---
## Outcome

Move remaining eligible solver temporaries to explicit scratch and isolate plain C kernels where practical. Integrate seven independently reviewed results and profile the combined serial solver. Keep C++ for host policy, RNG, and owned meshes or other nontrivial objects where raw storage adds risk without a clear benefit. Keep SI conversion separate.

## Technical contract

- Preserve installed headers and C/C++ ABI, CLI defaults, serial default, same-platform ordered output and winding, caller RNG, FP grouping and ties, visit/mutation order, status and exception behavior, and cached cut/range semantics.
- Workers keep stage entry points and common headers stable. New C99 kernels use borrowed inputs, bounded row spans, explicit counts and shortage. Host owns growth and failure translation; no live borrow crosses grow or rewind. Do not store live C++ objects in untyped rows. Do not retain large burst workspace merely to reduce request count.
- Shared base separates `process.cpp`, `mesh_validation.cpp`, `merge.cpp`, `decimate.cpp`, and `extrude.cpp`. `scratch_arena.h` supplies fixed aligned takes and rewinds; Clip uses it without changing spill policy. `ComputeApxPoints` borrows points for box/ordered hull output; `MctsOrderedHullScratch` isolates MCTS layout from solver orchestration.
- Keep returned hulls, backing meshes that escape a stage, and stored cut/cache contents independently owned. Shrink scope if no measured or ownership benefit, or if exactness depends on unsafe bounds or changing behavior. Report existing issues separately from this refactor.

## Plan

One worktree and one Herdr worker per row. Each owns listed files and new stage-prefixed source/test files. Orchestrator owns `build.zig`, shared headers, integration fixes, and run record. Integrate in listed order into local `main`.

1. **Clip** — `src/clip.cpp`, `src/clip.h`, `src/clip_storage.h`, `src/clip_vertex_table.h`, Clip tests. Already arena-backed; isolate useful straight-line kernels or remove redundant scratch/materialization. Keep cap order, geometric decline, shortage and spill cleanup distinct.
2. **MCTS** — `src/mcts.cpp`, `src/mcts.h`, `tests/check_mcts_order.cpp`. Evaluate indexed POD search/rollout rows for arena backing. Preserve pooled child ownership, root borrow, ties, cache decisions and next RNG values.
3. **BVH** — `src/bvh.{cpp,h}`, `src/mesh_validation.cpp`, `bench/quality.cpp`, validation BVH test. Move validation edge rows and BVH scratch to appropriate nonoverlapping live ranges. Keep borrowed vertices, triangle permutation, traversal, shared-point exclusion and failure diagnostics.
4. **Solver orchestration** — `src/process.cpp`. Trace frontier, worker and result lifetimes. Move eligible row/flag scratch only. Keep stage calls stable and preserve partition order and cache writes, including optional worker paths.
5. **Merge** — `src/merge.cpp`. Trace matrix, pair, order and score lifetimes. Preserve tie breaks, witness behavior, scoring inputs, and range updates. Keep `src/cost.*` shared and unchanged.
6. **Decimation** — `src/decimate.cpp`. Target edge rows and point-removal/compaction scratch. Preserve edge costs, endpoint ties, append order, and hull rebuild for both modes.
7. **Extrusion** — `src/extrude.cpp`. Target repeated mesh copies and temporary point/hull rows. Preserve ordered pair scan, overlap side classification, and two writes even when indices alias. Keep current normalized margin.

Review shared base before checkpointing or launching. Workers submit one local stage checkpoint or evidence that no safer conversion is worth adopting. No push. Orchestrator checks each diff, then reruns combined gates after integration. Preserve failed/unintegrated work and evidence.

## Acceptance

- Directed exact comparisons: Clip, MCTS, BVH/manifold, prepared/cached partition, merge ranges, decimation ties and budgets, extrusion with active overlap. Check shortage/rewind/reuse where scratch is introduced. Run strict C99 build and targeted Linux UBSan for new kernels.
- Combined Windows Debug and ReleaseFast tests, install, CLI OBJ/WRL and 14 exports; Linux matched-CPU install/bench and directed checks. Match ordered geometry, fit and collision probes on default controls and frozen teapot, Voronoi frame and Menger. Test applicable non-default settings separately, including `box`, restrictive hull/vertex budgets and extrusion.
- Profile matched clean builds against the shared checkpoint; also compare cold output and total delta against `a4a1c4b` to expose split overhead. Use `scripts/compare-cold-bench.py` on the frozen manifest with alternating ABBA/BAAB blocks. Keep preparation and warm/reuse samples, coarse phase measurements, clean cold wall/CPU, counted requests and cumulative bytes, peaks and artifact sizes separate. Do not report timings from counted builds or make speed claims under contention. Keep raw evidence under `build/bench/arena-followup/`.

## Checks

- Pre-launch base: Windows ReleaseFast test/install/bench 92/92; Debug test 74/74. Linux ReleaseFast install/build-bench 20/20 and three controls matched `a4a1c4b`.
- Windows: six complete cold case rows and eight collision probes matched `a4a1c4b`, including three frozen hull hashes. Installed headers and all 14 DLL exports/ordinals matched. Directed finalization digest `104a10564a2fc4a1` matched the pre-split static library with active merge, decimation and extrusion.
- Logs: `build/arena-followup-base*.log`; replays and artifacts: `build/bench/arena-followup/`. No worker changes or comparative timing yet.
