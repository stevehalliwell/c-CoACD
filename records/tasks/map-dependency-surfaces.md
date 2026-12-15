---
"id": "01a27acf-1ea8-789a-af11-f1b777625c52"
"name": "map-dependency-surfaces"
"created_at": "2026-12-15T17:45:23.880Z"
"desc": "Map vendored dependencies’ external call sites, call cadence, and data/lifetime coupling"
"tags": []
"status": "review"
"priority": 0
---
## Outcome

Map what CoACD consumes from each dependency and how often. Identify where narrow C-compatible interfaces could hide implementation without adding copies or calls at the wrong granularity.

## Technical contract

- Trace from exact first-party call sites and type uses to their enclosing solver loops. Include build/teardown, callbacks, allocation and lifetime coupling, data conversion, ordering, and exceptional branches. Separate production from probes, tests, and disabled integrations.
- Report static cadence (for example, one call per eligible cap) and cold dynamic counts for public fixtures where practical. Distinguish counts, estimates, and timing. Do not change production code or choose a new API.

## Acceptance

- One review document covers CDT, Bullet, QuickHull, nanoflann, and the in-tree Sobol sampler. Note optional dependencies separately.
- Each boundary shows first-party call sites, direction of type/data dependencies, owner and lifetime, loop cadence, noteworthy branches, and what a wrapper must preserve. Count-only runs verify ordered hull output against frozen references.

## Plan

- [x] Trace native uses and optional/test roots.
- [x] Count selected boundary calls on public cold fixtures.
- [x] Document coupling, candidate boundary granularity, and checks for a later wrapper.

## Checks

- [Dependency surface audit](../../bench/dependency-surfaces.md) records caller cadence, counts, lifetimes, and candidate seams. Source links checked against `cedb6e0`.
- Serial count overlay: 3/3 frozen cold outputs exact (Menger, Voron, teapot body). Clip caller totals and score/tree count identities reconciled. Local overlay and logs in ignored `build/bench/dependency-surface/`.
- No solver, build, or vendor changes. No latency or optional-path measurements claimed.
