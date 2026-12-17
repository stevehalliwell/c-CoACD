---
"id": "01a28126-77ae-7873-9f15-8bcc62e6d079"
"name": "convert-mcts-to-explicit-scratch"
"created_at": "2026-12-16T23:18:31.598Z"
"desc": "Convert MCTS search-state storage and mesh lifetimes after kernel and clipping cleanup. Preserve search order, tie breaks, and RNG."
"tags": []
"status": "done"
"priority": 0
"depends_on": ["tasks/port-kd-scoring-to-c99"]
---
## Outcome

Convert MCTS last. Preserve move and search order, tie breaks, cached-cut behavior, and caller RNG.

## Result

- Nodes and parts hold offsets and counts into worker-owned contiguous choice and move arrays. Rollout rewinds both temporary mesh slots and move rows. Copy only survivor choices, in order. Keep child meshes in stable logical slots and borrow the root without copying it. Ternary refinement reuses child and hull backing once tree evaluation ends. This remains a C++ owner for meshes and RNG; no C API change.
- Five direct profiles cover depth changes, no cut axes, growth beyond the 255-visit reserve hint, and fresh vs. reused workspaces. Cuts, path planes and caller RNG match the checkpoint on Windows and Linux (`87f0588e15d82dd4`). Linux UBSan passes. Final cold, allocation and size evidence: [continuation results](convert-dependencies-to-explicit-workspaces.md#conversion-results).
