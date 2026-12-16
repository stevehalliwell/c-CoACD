---
"id": "01a27c2c-6105-755e-8c04-f515b1339b1b"
"name": "adopt-local-hull-with-fixed-scratch"
"created_at": "2026-12-16T00:06:52.933Z"
"desc": "Adopt the fixed-scratch local hull and remove vendored Bullet and its selector."
"tags": []
"status": "done"
"priority": 0
---
## Outcome

Use the local unshrunk hull port with explicit scratch. Remove vendored Bullet and the build selector. Retain the original grid, predicates, vertex order, and face triangulation.

## Technical contract

- `deps_local_hull` borrows one aligned fixed-size scratch span, borrowed XYZ rows, and fixed output storage. Zero scratch for empty input. No allocator inside the kernel. On exhaustion return `DEPS_OUT_OF_MEMORY` without publishing partial output.
- Keep stack use bounded by input count limits. Recycle compact edge pairs and reuse the dead projection link for vertex order instead of a separate output-order array.
- Prepare in fixed scratch, size final output from exact counts, then emit straight into those buffers. Retain at most 1 MiB per worker; larger calls use a temporary slab. The solver may grow backing between attempts, never while the kernel borrows it.
- Use the local port with no Bullet fallback or live oracle in any build. Preserve the Ole Kniemeyer notice; do not change QuickHull or CDT algorithms.

## Acceptance

- Compare normal, degenerate, duplicate-heavy, and padded input against frozen ordered outputs captured before Bullet removal. Check alignment, exact and short scratch/output, transactional failure, and recovery.
- Confirm QuickHull decline takes the same local path and reuses workspace. Check normal hull, merge, and output finalization through clean default solver runs against ordered references.
- Distinguish kernel scratch span, solver slab reservation, and process peak memory. Compare uninstrumented cold times in interleaved order. No performance claim from instrumented replay or isolated kernel timing alone.

## Checks

- Both builds match 268 direct cases against Bullet on Windows and Linux. Exact-capacity recovery, short scratch/output, and misalignment checks pass. Forced QuickHull decline reaches the local path; large temporary slabs do not evict ordinary worker backing.
- Final Windows Debug, ReleaseFast install/tests, and opt-in hull adapter tests pass. Eight public meshes match frozen output, including full reusable-cut checks for five and repaired cold Voron/Menger. Tetrahedron CLI matches original output on each platform. Teapot decimation plus extrusion matches the original Windows OBJ.
- Edge pairs use 64 B instead of 80 B on x86-64. Removing the output-order array and narrowing edges cuts used scratch on the 2,048-point shell from 588,624 to 474,176 B vs the first local port.
- Before removing output staging: uncapped slabs added roughly 6 MiB to peak working set in the three-case ABBA run. With capped retention, one Menger pair measured 47.91 s Bullet / 48.68 s local, 179.8 / 182.1 MiB peak working set, and nearly identical process CPU.

### Default and direct output

- Prepare records exact counts and links emitting faces in existing edge storage. Emit directly to final vectors without a second scan of vertex rings. Remove 48 bytes of solver staging reservation per input point (one double XYZ and two int triples on tested targets), plus alignment padding and the output copies. Scratch now includes a small prepare header; this is not a 48-byte reduction in used kernel scratch or process memory.
- Windows Debug 34/34, ReleaseFast test/install 44/44, Bullet oracle 32/32, experimental adapters 36/36. Final C99 recheck covers malformed input, expired input borrow, short emit, and retry. 268 direct oracle cases exact on Windows and Linux. Linux install 12/12 and same-platform tetra CLI exact. Windows tetra and decimated/extruded teapot OBJ exact. Three installed headers and 14 Windows DLL exports unchanged. No Bullet hull object in the default archive.
- 12 frozen ordered hull outputs exact, including four private cold-only cases. Five public fixtures also passed full prepared/scored-cut/final-cache checks. Collision probes passed on the six public fixtures with probes in this run.
- ReleaseFast staged/direct ABBA: teapot wall 4.834–5.059 / 4.922–5.020 s; repaired Voronoi 4.760–4.953 / 4.819–4.941 s. All hull hashes exact. Across the two-fixture processes, working set 76.44–76.91 / 76.08–76.32 MiB. CPU 5.875–5.969 / 5.922–6.250 s. No demonstrated latency gain from removing staging.
- ReleaseFast Bullet/direct ABBA: repaired Menger wall 52.227–53.038 / 32.352–52.085 s, CPU 30.578–30.750 / 27.625–31.094 s. Working set 179.60–180.54 / 181.29–181.88 MiB; private commit 235.29–235.93 / 237.25–238.00 MiB. All hull hashes exact. The divergent timing is not a repeatable speedup. Evidence: `build/bench/bullet-default/`.
- Follow-up: measure exhaustion/retry rates and actual used scratch on real calls before changing the 128-byte-per-point starting reservation. Profile the ordered hull's share of cold time before another kernel pass.
- Raw results: `build/bench/bullet-adoption/`.

### Vendor removal

- Removed the nine vendored source/adapter files, backend selector, and live differential harness. Preserved the local port notice. `test-local-hull` now links only first-party code and checks the frozen digest for all 268 cases, scratch/output exhaustion, recovery, and QuickHull decline.
- Windows ReleaseFast test/install 44/44, Debug 34/34, experimental 36/36. Linux install 12/12 and frozen direct tests pass. Five representative solver runs match their full frozen references and ten probes pass. Same-platform tetrahedron CLI is byte-exact on Windows and Linux. Old flag rejected; three headers and 14 DLL exports unchanged. Evidence: `build/bench/bullet-removal/`.
