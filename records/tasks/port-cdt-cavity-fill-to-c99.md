---
"id": "01a28075-0756-7ed9-92dc-453d9c21f0fb"
"name": "port-cdt-cavity-fill-to-c99"
"created_at": "2026-12-16T20:04:42.966Z"
"desc": "Port ordered cavity retriangulation to strict C99, keeping triangle reuse and task stack order."
"tags": []
"status": "review"
"priority": 0
---
## Outcome

Cavity retriangulation runs in strict C99. Remove the staged C++ task type, Delaunay point selector, retriangulation loop, and neighbor-write adapter.

## Technical contract

- Borrow polygon, topology, outer-edge table, reusable triangle IDs and arena. Preserve stack growth, LIFO child/triangle order, predicate arguments and ties, link write order, and status. Do not change constraint discovery or production.

## Acceptance

- Direct C99 checks cover split order, cocircular ties, outer links, and task shortage. Windows and Linux captured/synthetic rows and statuses exact, with measured scratch peaks. Frozen Windows cold hulls/probes pass. Compare optimized code and paired warm/cold results against `a686b8c`.

## Checks

- Direct C99 fill checks pass. 17,251 captured caps and 71 synthetics per platform exact with unchanged scratch/flip peaks. Windows ReleaseFast 63/63; sixteen fresh processes pass frozen hull and probe checks.
- Staged CDT headers −213 lines; optimized kernel +253 B. No repeatable warm or cold gain. [Details](../../bench/cdt-c99-surface.md#c99-cavity-fill).
