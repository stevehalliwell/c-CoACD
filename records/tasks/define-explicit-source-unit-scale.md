---
"id": "01a286cd-ee59-77e3-9900-a6d43cdaaf78"
"name": "define-explicit-source-unit-scale"
"created_at": "2026-12-18T01:39:32.569Z"
"desc": "Define how callers supply a source length scale for SI conversion at ingress, separate from solver normalization."
"tags": []
"status": "needs-refinement"
"priority": 0
---
## Outcome

Define explicit SI length conversion for non-meter input. Separated from [dependency workspace conversion](convert-dependencies-to-explicit-workspaces.md); no implementation yet.

## Existing constraints

- Use an explicit meters-per-input-unit factor at ingress, before dimensionless solver normalization. Do not infer units from mesh size or mutate borrowed input.
- Preserve exact default behavior for meter input. Convert physical length parameters consistently; do not change dimensionless settings as part of conversion.

## Open questions

- How C, C++, and CLI callers supply the scale without breaking compatibility.
- Which parameters are physical versus normalized, how invalid scales are handled, and whether the original proposal to return hulls in meters should apply to all caller paths.
