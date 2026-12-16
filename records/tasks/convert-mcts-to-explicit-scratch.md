---
"id": "01a28126-77ae-7873-9f15-8bcc62e6d079"
"name": "convert-mcts-to-explicit-scratch"
"created_at": "2026-12-16T23:18:31.598Z"
"desc": "Convert MCTS search-state storage and mesh lifetimes after kernel and clipping cleanup. Preserve search order, tie breaks, and RNG."
"tags": []
"status": "needs-refinement"
"priority": 0
"depends_on": ["tasks/port-kd-scoring-to-c99"]
---
## Outcome

Convert MCTS last. Trace node/part storage and child-mesh lifetimes before replacing owning containers. Preserve move and search order, tie breaks, cached-cut behavior, and caller RNG. Scope and checks need refinement using the final upstream kernel contracts.
