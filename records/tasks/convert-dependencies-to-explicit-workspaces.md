---
"id": "01a27b94-f5fc-75f9-9f88-1ad50b3c9755"
"name": "convert-dependencies-to-explicit-workspaces"
"created_at": "2026-12-15T21:21:29.596Z"
"desc": "Convert dependency internals to plain state structs and static functions using caller-supplied workspaces."
"tags": []
"status": "needs-refinement"
"priority": 0
---
## Outcome

Attempt the same ownership refactor across all dependency implementations behind `src/deps.h`. Change the internals, not just the adapter signatures. Keep the original production backends.

## Technical contract

- Replace C++ objects with plain state structs and static or namespace-scoped functions. Pass inputs and workspaces explicitly. Do not hide allocation, reset, or cleanup in constructors or destructors.
- Give each dependency a caller-supplied allocator or memory block. Use it for internal scratch, with explicit arena reset and cleanup. Do not reset memory while a live result still uses it.
- Write outputs needed by later phases into separate caller-owned storage. In-place operations mutate storage the caller owns; they do not take ownership.
- Use SI for physical quantities. Mesh coordinates entering the solve and hull coordinates leaving it are in meters. Convert non-meter inputs once, before processing, using an explicit meters-per-input-unit factor. Do not infer units from mesh size or edit borrowed vertices in place.
- Keep unit conversion separate from existing dimensionless solver normalization. Convert physical length parameters consistently. Preserve exact default output for meter inputs and keep existing algorithms and backend selection.

## Proposed memory contract

```c
/* Shape only. Not public API. */
deps_status build(deps_rows input, workspace *scratch,
                  deps_output *points, deps_output *triangles);
```

- Workspace is plain data: views, cursors, counts, capacities, indices, and caller-supplied memory policy. Use free functions for algorithm steps and explicit setup, rewind, and release. No hidden mutable globals, implicit system-heap fallback, owning STL containers, or constructor/destructor lifetime work in converted internals. Immutable tables and stateless helpers are fine.
- Accept a caller-owned aligned block, an allocator, or both. Request aligned chunks only from a supplied allocator. With fixed storage or allocator failure, return `DEPS_OUT_OF_MEMORY`. Check size and alignment arithmetic. Do not relocate backing memory with outstanding borrows. Retain backing storage for reuse only within caller policy.
- One workspace per independent worker or operation. Reset logical scratch only after the last internal reader. Output storage stays disjoint from scratch and survives rewind and release. In-place mutation requires a writable caller span. Preserve each entry's append, failure, and empty-input semantics; do not treat exhaustion as a decline.
- Use caller-owned output storage. Change private `deps.h` signatures and callers together as needed; keep the complete solver working and preserve the public API. Share primitives when a second dependency needs them.

## Slices and acceptance

- Start each dependency with a deterministic dataset, contract tests through `deps.h`, and an opt-in benchmark against unchanged internals. Use the `c-tool-starter` test and bench helpers. Freeze observed behavior before swapping implementations. If the private interface moves, port calls without changing expected results.
- Convert one production dependency at a time. Preserve floating-point behavior, traversal and tie order, output order, fallback, and vendor notices. Keep an independent old implementation or frozen oracle available for verification.
- Compare old vs. new on direct empty, degenerate, typical, and growth cases plus frozen solver cases. Exercise fixed storage, exact capacity, injected allocator failure, reuse after failure, alternating sizes, and two independent workspaces. Check results after scratch rewind and release. Trace allocations to confirm scratch uses only supplied memory. Report latency and peaks separately; do not infer a speedup.
- Keep SI ingress separate from the first dependency conversion. CoACD already normalizes internally and recovers geometry after the solve. Apply source-unit conversion before normalization and leave the existing meter path unchanged. Settle the API/CLI scale contract before that slice.
- Production inventory: QuickHull owns per-worker face, edge, queue, and point buffers; Bullet owns per-call aligned pools and arrays; nanoflann owns clouds and a PMR arena with system-heap overflow; CDT builds call-local triangulation and container state; Sobol already uses pure helpers and an immutable table. Assess opt-in adapters after production slices. Do not fork vendor internals for them without a separate scope decision.

## Continuation after CDT adoption

KD, ordered hull, QuickHull, and CDT now use local implementations in production. The earlier dependency inventory above is historical. Resume at the first unfinished implementation in this order; task records own scope and validation:

1. [Remove unused geometry and logging backends](remove-unused-geometry-and-logging-backends.md).
2. [Simplify mesh validation](simplify-mesh-validation.md).
3. [Convert clipping](convert-clipping-to-explicit-scratch.md).
4. [Port ordered hull](port-ordered-hull-to-c99.md).
5. [Port KD scoring](port-kd-scoring-to-c99.md).
6. [Convert MCTS](convert-mcts-to-explicit-scratch.md).

Keep each checkpoint reviewable. Preserve the installed C and C++ APIs, serial default, exact ordered results and RNG. Keep SI separate.

## Open questions
- For the SI slice, define how API and CLI callers declare source units or scale. Document which parameters are physical lengths and which are dimensionless.
