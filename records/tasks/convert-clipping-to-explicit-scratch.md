---
"id": "01a28126-77ae-75d4-ad28-0682987f85d9"
"name": "convert-clipping-to-explicit-scratch"
"created_at": "2026-12-16T23:18:31.598Z"
"desc": "Move Clip temporaries and lookup tables to plain state and explicit scratch. Preserve ordered cap and child output."
"tags": []
"status": "done"
"priority": 0
"depends_on": ["tasks/simplify-mesh-validation"]
---
## Outcome

Convert `Clip` to plain state and explicit scratch in small slices, starting with source-vertex remapping. Preserve first-match border IDs, cap rows, and ordered children. Measure the existing maps before revisiting the previously slower flat cap table.

## Source-vertex lookup

- Count-only baseline, teapot/frame/Menger: 270/13/387 nonempty maps in 5,974/1,710/24,318 clips; peaks 349/1/444 entries. Median nonempty occupancy 7.15%/0.021%/0.95%. Even lazy dense tables would initialize 1.18/0.37/24.71 MB of cumulative payload. Evidence: `build/bench/local-cleanup/clip-lookup/`.
- Replaced the source-ID tree with an insert-only table in `src/clip_vertex_table.h`. The C99 table borrows storage and reports shortage before mutation; Clip lazily allocates and grows backing. Preserve first-match border IDs. Edge and cap maps are unchanged. This is separate from post-cap border remapping (experiment 16).
- Replayed 216 direct clips against `65bce2e` on Windows and Linux. Ordered points and triangles, bounds, plane and status digest exact (`24d55c3ab0b34bb8`). Strict C99 table check and Linux UBSan pass. Windows Debug and ReleaseFast test 68/68 each; Windows ReleaseFast install/bench 21/21, all 14 exports unchanged. Linux install/bench 20/20. Windows 24 cold runs across teapot, frame and Menger exact; Linux five cold cases and eight probes exact.
- From replay occupancy and verified 40-byte libc++ map nodes: lookup scratch requests 21,489→1,612 / 13→13 / 56,929→2,567, not ordinary `new` counts. Cumulative table payload 859,560→930,880 / 520→416 / 2,277,160→2,207,584 B, including all growth rows. Peak current table payload 13,960→8,192 / 40→32 / 17,760→8,192 B. Retained arena rows from prior growth put peak per-clip table payload at 16,352 / 32 / 16,352 B. These are table-only measurements, not process peaks.
- Windows median cold wall −0.2% / +1.8% / −0.8%, CPU −1.7% / +0.4% / −1.5%. Short run; last Menger sample resumed after harness timeout. No speed or process peak-memory claim. Windows static archive 617,674→617,798 B, DLL 737,792→738,304 B. Raw samples and replay: `build/bench/local-cleanup/clip-vertex/`.

## Clip workspace

- Replaced PMR temporaries with borrowed row descriptors and an explicit per-call arena cursor. Owner keeps the lazy 2 MiB slab and supplies a spill callback, then releases spill blocks after the call. Growth does not invalidate existing borrows before reset. Both output meshes belong to the caller. Shortage still throws; geometric decline still returns `false`.
- Replaced the two remaining node-based lookup maps with insert-only tables. The tables never drive iteration: preserve all six on-plane edge assignments and the directed cap seed/BFS order. The CDT output callback grows arena rows and publishes the count only on success.
- Direct 216-clip digest and ReleaseFast install/bench/test 86/86 pass. The final Windows cold block matched all 12 runs, including both clearance probes per teapot run. Median wall teapot/frame/Menger +0.7% / +0.0% / +2.4%, CPU +0.9% / −0.9% / +3.4%. One block; not a general speed claim. Linux build/install 20/20. Evidence: `build/bench/local-cleanup/c-style/clip-final*`.

- Final fixed-scratch/overflow tests and directed clip replay also pass under Linux UBSan. The bundled cold comparison did not repeat the isolated Menger slowdown; see [final results](convert-dependencies-to-explicit-workspaces.md#conversion-results). No isolated performance claim.
