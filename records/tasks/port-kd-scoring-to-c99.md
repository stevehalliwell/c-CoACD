---
"id": "01a28126-77ae-7289-8202-e5439b6d9f17"
"name": "port-kd-scoring-to-c99"
"created_at": "2026-12-16T23:18:31.598Z"
"desc": "Port ordered KD and face scoring internals to strict C99 with explicit scratch and exact score and neighbor order."
"tags": []
"status": "done"
"priority": 0
"depends_on": ["tasks/port-ordered-hull-to-c99"]
---
## Outcome

Convert the local linear gate, ordered KD queries and face scoring to strict C99. Preserve neighbor IDs, ties, score bits, empty-input behavior, and scratch reuse. Keep sampling and caller RNG unchanged.

## Result

- `src/score_kd3.c` owns linear distance, ordered KD build/traversal, and face scoring. The C++ adapter owns retained scratch, frame growth and exhaustion translation. The C kernel borrows both trees, shares DFS frames, and writes caller-owned results without allocation.
- Ordered 1-NN and 10-NN fixtures, exact score tests, deep DFS frame shortages and zero-request reuse pass. Linux ordered-neighbor and allocation checks pass; strict C99 kernel UBSan passes. Windows stage-only teapot, frame and Menger hulls/probes match. See [final comparison](convert-dependencies-to-explicit-workspaces.md#conversion-results). No isolated speed claim.
