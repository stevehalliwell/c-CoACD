---
"id": "01a285d0-afcf-79e3-8e20-a5a5c36ad20b"
"name": "adopt-triangle-bvh-merge-score"
"created_at": "2026-12-17T21:02:55.951Z"
"desc": "Replace KD face scoring in merge with the tested direct triangle BVH. Keep KD partition scoring and public interfaces unchanged."
"tags": []
"status": "done"
"priority": 0
"depends_on": ["tasks/compare-merge-score-spatial-indexes"]
---
## Outcome

Use direct sampled-to-triangle BVH distance as the only production merge face scorer. Adopt the [reviewed spike](compare-merge-score-spatial-indexes.md) without BVH tuning.

## Technical contract

- Keep both sample passes and their RNG draw order, volume term, vertex distance gate, matrix and merge policy, finalization, and public interfaces. Triangle score may change merge costs, output, and merge validity ranges relative to KD.
- Keep KD sampled-face scoring in partition. Cut search, scored cut reuse, and MCTS stay unchanged. Release partition KD backing before merge; carry forward only sample buffers and ordered hull backing.
- Merge owns one retained BVH block per worker. Reserve for the larger direction before borrowing rows. Rewind each direction on success and shortage. No KD fallback or new heap requests per query. No persistent tree or output references into scratch.

## Acceptance

- Independent exhaustive triangle scoring on directed, thin/degenerate, varied, and padded rows. Test exact and one-byte-short capacity, rewind, recovery, and reuse.
- Exact match to the approved triangle spike on the ten tested inputs: exported geometry, fit and native Box3D checks. This is an adoption check, not a new demand for KD equivalence.
- Existing partition score, cache reuse and finalization checks pass. Installed files and Windows exports unchanged. No new speed claim without a separate clean comparison.

## Checks

- Windows ReleaseFast `102/102`, Debug `84/84` Zig steps. Independent long-double oracle: 15,537 distances and 78 varied pairs. Exact layout, rewind to nonzero mark after one-byte shortage in either direction, unchanged failed output, reuse and grow checks. Targeted UBSan pass.
- All ten Windows fixture outputs match the approved triangle spike: byte-identical OBJs, exact fit and probes, and identical native Box3D rows. Teapot warm reuses 31 cuts with no search; cache range `0.11796575395184368 / 8 / 32` exact against a fresh solve and matches the spike.
- Windows 14 export names and ordinals, installed headers and notices exact vs KD baseline. Installed strict C99 compile/link/runtime pass. Native CLI with merge emits OBJ/WRL; `--no-merge` bytes match KD. Unsupported `--help` reproduces the same missing-input failure before merge on both builds; unchanged.
- Linux glibc 2.36 `znver4` cross-build `15/15`; merge scorer oracle, merge ordering and finalization pass in local container. Standard-thread merge/process compile smoke only. Threaded runtime and OpenMP not validated.
- Logs: `build/bench/triangle-bvh-adoption/`. Fixture parity: `parity/summary.json`. No new timing claim; profile and tune BVH separately.
