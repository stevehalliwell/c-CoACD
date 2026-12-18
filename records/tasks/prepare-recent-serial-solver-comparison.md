---
"id": "01a28663-f5fd-7d48-80c6-9e798480feb2"
"name": "prepare-recent-serial-solver-comparison"
"created_at": "2026-12-17T23:43:47.709Z"
"desc": "Stage a matched Windows comparison of the Dec 15 serial core and current solver, with attribution checkpoints, frozen collision fixtures, and a separate smoke run."
"tags": []
"status": "done"
"priority": 0
"depends_on": ["tasks/compare-merge-bvh-centroid-keys"]
---
## Outcome

Prepare a reproducible comparison of the last several days of serial solver changes. Separate structural work, the intentional merge-scoring change, and the exact BVH tuning. Do not start long timing runs on a busy host.

## Technical contract

- Four pins: `0b98f0c` (Dec 15, before CDT/arena/KD changes), `ed0f7e1` (last production KD), `c9fad78` (first production triangle merge BVH), `e0206da` (last-hit hint and midpoint cache). Same Windows Zig 0.17.0 ReleaseFast `znver4` serial build settings. Adapt only the Dec 15 benchmark build and BVH view, not the solver. Recover its CDT from the recorded local submodule pin.
- Freeze the ten previously qualified OBJ fixtures and probes. Use matched settings, shared fit/export surface, and pinned native Box3D probe. Baseline differences are results, not reasons to loosen hard checks. Require first vs tuned BVH to match exactly. Retain raw diagnostics under ignored `build/`; do not remove existing evidence or worktrees.
- Smoke and quality runs are not performance samples. Prepare two interleaved forward/reverse cold blocks on the three central fixtures plus lid, Spot and the changed anonymous holdout. Report cold solve wall, process CPU, two OS peaks, and native/artifact sizes separately. Do not add medians across fixtures. Defer warm reuse and allocation diagnostics to separate runs.

## Acceptance

- Stage and fingerprint all four binaries, fixtures, runner and local pin. Verify common benchmark settings, hard checks, repeated-output policy and exact first vs tuned BVH. Exercise the runner with smoke, not a headline timing result.
- Hand off a checked timing command and explicit quiet-host gate. Do not commit or publish private paths, hashes, exports, or reports.

## Checks

- Four isolated snapshot builds passed 7/7 steps each. Dec 15 overlay changes only the benchmark fit view and build/export harness. All builds report `0.17.0 / fast / znver4`.
- Smoke 40/40 passed ordered export, finite/convex/closed outward hulls, caps, fit, frozen probes and native Box3D. Dec 15 vs final KD: all ten exact. First BVH vs tuned BVH: all ten exact. The only geometry differences across Dec 15 to current are the two already reviewed KD-to-triangle changes on Menger and one anonymous holdout.
- Earlier busy-host test stopped before any solve at 72.4–84.3% total CPU. Reproduction and evidence index: `build/bench/recent-serial-comparison/README.md`. Fingerprints: `stage/pins.json` and `smoke/summary.json`. Keep prior records and worktrees intact. No production code change.

## Cold comparison results

- 96 fresh solves passed all smoke-pinned output and native checks. Six fixtures, two forward/reverse blocks, four processes per arm per fixture. Resumed whole blocks after a host-load guard and a tool timeout. Excluded the incomplete block and repeated it in full. Complete block boundary CPU 9.8–35.0%; no inside-block background measurements.
- Dec 15 to current: cold wall 23.44–48.64% lower, process CPU 22.31–47.71% lower across six fixtures. Menger 20.856 to 10.713 s wall; teapot 2.013 to 1.165 s. Final KD beat Dec 15 wall time by 16.79–23.61% with exact geometry. The triangle scorer gave the largest additional Menger gain (30.62% less wall vs KD).
- Exact BVH tuning vs first BVH: Menger −11.02% wall, −10.37% CPU; teapot −8.10% wall, −7.19% CPU. Both blocks agree on direction for these fixtures. Voron frame −0.47% wall and +1.04% CPU, with CPU direction split across blocks; no clear tuning benefit there.
- Full evidence: `build/bench/recent-serial-comparison/cold-comparison/{summary.json,results.md,host.jsonl}`. Results separate process-level peaks, executable bytes, and cooked geometry from solve times. One Windows host and fixed settings; no cross-platform or warm claim.
