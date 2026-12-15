---
"id": "01a27ae2-9bcc-7137-a2d5-be91cbcd37fc"
"name": "remove-leaked-dependency-types"
"created_at": "2026-12-15T18:06:41.100Z"
"desc": "Remove vendor types still embedded in core data and scratch after call isolation"
"tags": []
"status": "needs-refinement"
"priority": 0
"depends_on": ["tasks/put-dependencies-behind-c99-interface"]
---
## Outcome

Remove vendor types that still leak through core structs or headers after dependency calls move behind `deps.h`. Keep this separate from migrating call sites.

## Open questions

- Inventory remaining type leaks after the call-boundary task. Refine replacements and acceptance from that inventory.
