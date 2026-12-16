---
"id": "01a27c6c-fba6-7f5c-bc11-f818f84cadca"
"name": "use-local-ordered-hull-by-default"
"created_at": "2026-12-16T01:17:26.822Z"
"desc": "Use only the local fixed-scratch ordered hull, without vendored Bullet or a backend selector."
"tags": []
"status": "accepted"
"revisit_triggers": ["ordered-hull-drift","cold-hull-resource-regression"]
---
## Decision

Use only the local fixed-scratch port of Bullet's unshrunk Preparata–Hong hull for the ordered hull path. Keep the original algorithm, quantization, and order. Remove the vendor source and build switch; retain attribution and frozen ordered output checks. Keep QuickHull for MCTS trials and the local hull for its fallback.

## Evidence and alternatives

Both arena prototypes matched the original on 1,630 live calls. The local port has less source than the pruned Bullet variant with no clear performance disadvantage in isolated timings. The integrated local build matched frozen solver output. Whole-solver speedup was not established; user approved removing Bullet and its selector. [Adoption evidence](../tasks/adopt-local-hull-with-fixed-scratch.md).

## Consequences and guardrails

Use caller-owned bounded scratch and exact output row counts. No heap fallback inside the kernel. Preserve public APIs, ordered output, attribution, and default serial execution. Other hull algorithms remain opt-in; the rationale in [original hull decision](retain-original-hull-backends.md) still applies to them.

## Revisit trigger

- `ordered-hull-drift`: a representative same-platform result changes bytes or fails a collision check.
- `cold-hull-resource-regression`: repeated cold measurements show a material latency or memory regression attributable to this path.
