---
"id": "01a287c9-dc32-7de2-a774-cfafbc4bd77f"
"name": "compare-trial-hull-staged-planes"
"created_at": "2026-12-18T06:14:42.994Z"
"desc": "Test ordered contiguous face-plane reads in trial QuickHull reassignment. Keep only a repeatable cold solve win."
"tags": []
"status": "done"
"priority": 0
---
## Outcome

Test whether contiguous face planes speed up trial QuickHull conflict reassignment. Baseline `07cd6a3` has the same solver as `342b75c`.

## Technical contract

After face construction, reuse dead horizon and side-edge bytes for planes in the original horizon order. Read a mutable face only on a hit. Preserve predicates, first match, queue order, resource status, scratch capacity and output bytes. Fall back to direct tests if the buffer cannot fit the planes. No changes to hull policy, repair, or public APIs.

## Acceptance

- Pass direct ordered QuickHull oracles. Compare per-attempt status, scratch requirement, counts and full-precision ordered hull rows on the five pilot fixtures.
- Require repeatable clean cold solve gains on repaired fixtures without material valid-control regressions. Use paired, rotated Windows MSVC ABI runs with the existing trial-hull pilot controls. Report whole-process CPU separately.

## Checks

- Candidate only in ignored staging. Both Windows Zig 0.17 MSVC ABI ReleaseFast builds passed 99/99 steps and the 4,108 ordered hull oracle comparisons. All 33,506 trial hulls from the five fixtures matched full-precision ordered rows; 33,546 prepare attempts matched status, required bytes and counts, including 40 shortage retries. Prepared and hull OBJ hashes matched.
- First complete clean-build run: four pairs per fixture, two rotated blocks, 13 wins and 7 losses. Median paired solver wall changes: open cube −0.22%, Kettle −2.02%, KitchenPot −2.44%, teapot −0.69%, Spot +0.96%. Whole-process CPU changes: +0.74%, −2.74%, 0.00%, +0.98%, −1.25%. Block-start load 5.2–34.9%, not monitored within blocks. Individual pairs ranged from −14.90% to +17.37%; do not use this run alone to adopt.
- Completed the four remaining confirmation blocks after host load dropped. Retained six previously complete, guard-passing blocks. Confirmation: 11 wins and 9 losses. Median paired solver wall changes: open cube +6.35%, Kettle −0.72%, KitchenPot −0.87%, teapot +0.05%, Spot +2.58%. Whole-process CPU changes: +4.20%, +0.20%, −0.73%, −1.91%, +1.91%. Block-start load 1.0–33.7%, not monitored within blocks.
- Not adopted. Both repaired-fixture gains fell below 1% in confirmation; the valid Spot control was slower in both runs. The result does not support a repeatable general win. No production code changed.
- Local evidence and resumable runner: `build/bench/trial-hull-staged-planes/`.
