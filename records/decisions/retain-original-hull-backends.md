---
"id": "01a27b92-850d-7fbe-a150-e4f51e6caf8f"
"name": "retain-original-hull-backends"
"created_at": "2026-12-15T21:18:49.613Z"
"desc": "Retain QuickHull for trials and Bullet for partition, merge, and final hulls."
"tags": []
"status": "superseded"
"revisit_triggers": ["measured-quality-preserving-benefit"]
---
## Decision

Superseded for Bullet's implementation by [the local ordered hull default](use-local-ordered-hull-by-default.md). The QuickHull and experimental-backend conclusions still apply.

Keep vendored QuickHull for MCTS trials and Bullet for partition scoring, merge, final hulls, and trial fallback. Tests did not justify a production swap.

## Evidence and alternatives

- Box3D final took 4.031 s median versus 4.061 s for Bullet on teapot body, with overlapping ranges. Box3D fell back 241 of 298 times and failed the zero-delta fit gate on torus.
- Qhull final gave the visually preferred teapot and built a valid Box3D compound. It failed the zero-delta fit gate on torus and teapot body. Visual preference did not warrant a general replacement.
- With Qhull final fixed, Qhull and `convhull_3d` trials produced identical ordered outputs on four fixtures but were 2.8× and 4.8× slower than QuickHull on teapot body. Trial requests and applied splits stayed constant. Neither improved every fit metric.

Evidence: [replacement matrix](../tasks/compare-hull-backend-replacement-matrix.md), [trial comparison](../tasks/compare-double-precision-trial-hulls.md).

## Consequences and guardrails

Keep alternatives opt-in for comparison only. No production dependency change, public API change, or `c-asset-proc` build.

## Revisit trigger

Revisit when representative cold runs show a repeatable speed or collision-quality benefit without violating the agreed output and quality requirements.
