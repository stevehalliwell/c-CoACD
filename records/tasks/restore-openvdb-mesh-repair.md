---
"id": "01a2871a-9460-7d77-a1bc-3fbb6d446029"
"name": "restore-openvdb-mesh-repair"
"created_at": "2026-12-18T03:03:15.808Z"
"desc": "Restore OpenVDB mesh repair in an opt-in CoACD build. Auto repairs failed qualification only."
"tags": []
"status": "review"
"priority": 0
---
## Outcome

Restore OpenVDB repair in CoACD for Workbench and other native callers. Keep the dependency-free Zig build and valid-input solver behavior.

## Technical contract

Historical checkpoint `5f537bd`. For the current build, see [Zig repair integration](build-openvdb-repair-with-zig.md).

- Checkpoint CMake build used a compiler-matched `OpenVDB::openvdb` dependency. The solver remains serial. Repair can use OpenVDB's threads.
- C++, C99 and CLI share qualification after normalization. `auto` reports a topology or intersection refusal, runs the original signed-distance remesh once if available, then validates its derivative. `on` forces remeshing when available and otherwise refuses. `off` validates without repairing. Do not retry solver, resource or invalid-input failures as repair.
- Keep asset recovery bounds from the original input. Use repaired search bounds. Do not modify caller geometry. Prepared contexts retain the derivative and do not repeat repair on a cache hit.
- Use the native CMake build to get a working checkpoint first. Move OpenVDB to the Zig build in follow-up work, then profile and clean it up. Cross-process C99 cache transport, stable numeric diagnostics, and the downstream pin change are separate.

## Acceptance

- Test Auto/Off exact on an already valid mesh, Auto repair on an open and a self-intersecting fixture, strict Off refusal, and On in both builds. Verify repair result validation, C99 context reuse, and the CLI remesh path.
- Qualify the touching chair with repaired preparation; run the solver and record repair time separately. Smoke the matched native Windows Workbench worker before recommending a new pin. Do not infer collision equivalence from manifold qualification.

## Checks

- Windows MSVC 19.38 Release: repair-enabled CTest 2/2 and no-repair preprocessing test passed. Matched the existing OpenVDB 8.2.0 build through local CMake package metadata; no dependency rebuilt from scratch. Installed DLL has 14 exports. CLI Auto reports and repairs an open cube, emits qualified remesh and hulls. Off refuses and emits neither.
- Windows Zig ReleaseFast and Debug passed 86/86 steps each. Ordered cold hulls and fit matched `61c3b8c` on three public meshes. No OpenVDB dependency in Zig yet.
- Unchanged native Workbench worker passed both bridge tests. Closed input prepared byte-identically in Auto and Off. Auto repaired open and intersecting fixtures; Off rejected both. One chair run: prepare process 256 ms, 74,540 triangles, six hulls. Fresh and warm worker searches matched ordered hull bytes and exact output range. Full Workbench preview check passed range hits, cut reuse, cancellation, Keep, and Undo/Redo. No repaired-chair cooking or native fit/clearance gate claimed.
- Local raw evidence: `build/bench/restore-openvdb/`.
