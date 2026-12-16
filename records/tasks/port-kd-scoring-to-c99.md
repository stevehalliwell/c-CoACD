---
"id": "01a28126-77ae-7289-8202-e5439b6d9f17"
"name": "port-kd-scoring-to-c99"
"created_at": "2026-12-16T23:18:31.598Z"
"desc": "Port ordered KD and face scoring internals to strict C99 with explicit scratch and exact score and neighbor order."
"tags": []
"status": "needs-refinement"
"priority": 0
"depends_on": ["tasks/port-ordered-hull-to-c99"]
---
## Outcome

Convert the local linear gate, ordered KD queries and face scoring to strict C99. Preserve neighbor IDs, ties, score bits, empty-input behavior, and scratch reuse. Keep sampling and caller RNG unchanged.
