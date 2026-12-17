---
"id": "01a282e1-3c9f-7ffe-ac83-cf5a31b8f87c"
"name": "adopt-kd-sibling-frame-snapshots"
"created_at": "2026-12-17T07:22:08.927Z"
"desc": "Replace the KD search frame in place with the exact, tested deferred sibling snapshot and verify the production code without changing scratch ownership."
"tags": []
"status": "done"
"priority": 0
"depends_on": ["tasks/compare-kd-sibling-frame-snapshots"]
---
## Outcome

Adopt deferred sibling snapshots in `KdSearchFrame`. Remove restore-only stack work without changing the KD scratch owner or frame stride.

## Technical contract

- Replace the existing search fields in place. Each pending sibling owns its complete axis-distance state. Pop before deciding to descend. Restore no parent frame.
- Use the tested search from `compare-kd-sibling-frame-snapshots`, with only the production type/member names and explanatory comment changed. Keep split and leaf order, `bound + cut - prior`, leaf cutoff timing, ties, output order, and shared build/search frames.
- Keep public interfaces, scratch growth/release and frame sufficiency unchanged. Keep duplicate replay layouts and trace code out of production.

## Acceptance

- Verify production search matches the experiment after private names and comments are normalized. Confirm the 48 B search frame and 120 B shared frame on the measured target.
- Run solver tests and frozen cold exactness checks. Carry forward prior isolated timing as experiment evidence, not a whole-solve speedup claim.

## Result

`src/score_kd3.c` and `src/score_kd3.h` now use one layout for deferred siblings. A frame stays pending until its accept/prune decision, then leaves the stack. No restore flag, saved parent axis, or restore-only pop. `KdFrame` remains build-sized, so `deps_score.cpp` allocation and scratch lifetime stay unchanged.

## Checks

- Production source matches the tested candidate after private names and one comment are normalized. Windows `znver4` Zig 0.17 `-O3` kernel assembly matches except file metadata. Search frame 48 B, shared frame 120 B.
- Windows ReleaseFast `install test build-bench` 100/100 build steps; Debug `test` 82/82. Frozen teapot, Voronoi frame, and Menger match ordered hulls, fit, and available collision probes.
- Installed public headers byte-identical; all 14 Windows export names and ordinals unchanged. No Linux or threaded runtime claim.
- Evidence: `build/bench/kd-sibling-frames/{production-fast.log,production-debug.log,production-frozen/,production-frame-layout.txt,production-exports.txt}`. No new timing claims; use the comparison task for replay and cold timings.
