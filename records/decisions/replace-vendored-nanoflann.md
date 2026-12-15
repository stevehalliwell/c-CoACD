---
"id": "01a27bfe-69f8-7239-84e1-8063160a61d7"
"name": "replace-vendored-nanoflann"
"created_at": "2026-12-15T23:16:40.568Z"
"desc": "Use linear scan for pair gates and ordered KD3 for face scoring; remove vendored nanoflann."
"tags": []
"status": "accepted"
"revisit_triggers": ["ordered-score-change","large-pair-gate-regression"]
---
## Decision

Use linear scan for the 1-NN pair gate and local ordered KD3 for 10-NN face scoring. Remove both experimental vendor backends from source and builds. Retain the required BSD attribution for the KD3 port. QuickHull and Bullet stay unchanged.

## Evidence and alternatives

- Gate median measured size: 45 and 67 vertices. Only 22 of 16,915 calls had a side above 256 vertices. Linear won the median for all 12 real-pair replay groups. The old tree won 2 of 72 group rounds; it won all six rounds at synthetic 4,096×4,096.
- KD3 matched the original tree’s ordered 1-NN and 10-NN IDs and squared distances on 1,196 queries. PicoTree changed a score at the tenth-neighbor tie and owned its build storage.
- Linear 10-NN is not a substitute: equal-distance samples can choose different triangles.

## Consequences and guardrails

`src/deps_score.cpp` owns the scoring seam. Pair gating needs no workspace. Two ordered trees borrow input and backing through both face passes. Preserve exact scores, RNG, and ordered hull output; no public API change. Synthetic very large balanced pairs can be slower with linear scan.

## Revisit trigger

- `ordered-score-change`: an ordered neighbor, score bit, or frozen hull differs on a supported build.
- `large-pair-gate-regression`: representative cold traces show large balanced pairs frequent enough to cause a measurable regression. Compare a gated local KD3 path, not a restored vendor dependency by default.
