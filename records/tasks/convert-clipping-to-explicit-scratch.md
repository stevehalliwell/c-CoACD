---
"id": "01a28126-77ae-75d4-ad28-0682987f85d9"
"name": "convert-clipping-to-explicit-scratch"
"created_at": "2026-12-16T23:18:31.598Z"
"desc": "Move Clip temporaries and lookup tables to plain state and explicit scratch. Preserve ordered cap and child output."
"tags": []
"status": "needs-refinement"
"priority": 0
"depends_on": ["tasks/simplify-mesh-validation"]
---
## Outcome

Convert `Clip` to plain state and explicit scratch in small slices, starting with source-vertex remapping. Preserve first-match border IDs, cap rows, and ordered children. Measure the existing maps before revisiting the previously slower flat cap table.
