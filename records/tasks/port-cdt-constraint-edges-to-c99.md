---
"id": "01a28067-aa89-72dd-b3e6-a01f65b130a1"
"name": "port-cdt-constraint-edges-to-c99"
"created_at": "2026-12-16T19:50:07.241Z"
"desc": "Remove the staged CDT Edge and table adapters. Use C99 canonical edges and reuse insertion slots for hanging boundaries."
"tags": []
"status": "review"
"priority": 0
---
## Outcome

Staged constraint edges use a plain C99 pair and direct arena table operations. Remove vendor `Edge` and the C++ table adapter.

## Technical contract

- Keep canonical endpoint order, key bits, LIFO order, insert/assign distinctions, split removal order, and arena errors. Reuse the returned slot for duplicate cavity edges instead of probing again. Leave production and cavity triangulation order alone.

## Acceptance

- Strict C99 tests cover pair ordering through the index limit, assign vs duplicate insert, and shortage. Windows and Linux capture and synthetic replay exact with unchanged scratch peaks; frozen Windows hulls and probes. Compare optimized code and paired warm timings against `4fdcc4d`.

## Checks

- 40,000 C99 table operations passed with limit-key and shortage cases. Exact 17,251 captures and 71 synthetics per platform; same scratch and flip peaks. Windows build/test 59/59; sixteen fresh cold processes match hulls and probes. Kernel code −371 B, no warm gain, public frame slower. [Details](../../bench/cdt-c99-surface.md#c99-constraint-edges).
