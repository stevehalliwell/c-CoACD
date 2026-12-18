---
"id": "01a287c1-b016-745b-b8e4-7e319dda4cbe"
"name": "compare-trial-hull-face-threshold"
"created_at": "2026-12-18T06:05:47.414Z"
"desc": "Measure reusing the exact QuickHull outside-test threshold for each face. Keep only a repeatable cold solve win."
"tags": []
"status": "done"
"priority": 0
---
## Outcome

Test one threshold multiplication per trial QuickHull face rather than per positive-distance conflict test. Compare with `342b75c`.

## Technical contract

Replace the stored normal length squared with `epsilon_sq * length_sq` in the same face row. Keep float grouping, strict comparisons, first-match assignment, topology mutation, retry and fallback policy, output order, and scratch size. No public API or repair change.

## Acceptance

- Direct ordered QuickHull oracles pass. Shadow compares per-attempt statuses, output counts, required scratch, ordered point bits and face rows on the three repaired fixtures and two valid controls.
- Pair clean cold Windows MSVC ABI solves under the same settings as the Clip experiment. Retain only a repeatable repaired-fixture solver win with no material regression on valid controls. Process CPU is separate from solver wall time.

## Checks

- Rejected. No production code changed. Windows Zig 0.17 ReleaseFast repair-enabled candidate and shadow passed 99/99 steps each. Ordered oracle matched 4,108 cases, including one geometric decline.
- Five pilot fixtures: 33,506 completed trial hulls and 33,546 preparation attempts matched. Shadow compared counts, statuses, scratch bytes required, and bit-exact ordered output, including 40 shortage retries. No geometric decline in this cohort. Prepared and hull OBJ hashes matched checkpoint outputs.
- Four paired cold solves per fixture in two rotated blocks. Host CPU load before each block: 4.7–31.1%; unmeasured within blocks. Held fixture and search settings from the packed Clip comparison. Solver wall: 9 wins, 1 tie, 10 losses. Median paired change (higher is slower): open cube +0.40%, Kettle +0.57%, KitchenPot −0.20%, teapot +0.18%, Spot +3.20%. Whole-process CPU: −1.76%, −0.65%, +3.70%, +1.53%, +1.54%, respectively.
- Standalone `-O3` MSVC ABI assembly removes the threshold multiply from the positive branch. Both arms already load point XYZ once per point before the face loop. The face loop still reads an ID, multiplies by the 52-byte face stride, and loads plane fields. Next lead: test staging the new faces' planes in horizon order, with existing scratch if it fits, and look up the mutable face only after a hit. No evidence of a staging win yet.
- Local evidence: `build/bench/trial-hull-face-threshold/`.
