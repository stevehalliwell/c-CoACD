---
"id": "01a27e43-1a39-75df-ad3c-77de807a9804"
"name": "port-cdt-triangle-walk-to-c99"
"created_at": "2026-12-16T09:50:56.569Z"
"desc": "Port ordered cap triangle walking to C99 and reuse terminal edge signs instead of evaluating them twice."
"tags": []
"status": "review"
"priority": 0
---
## Outcome

The cap's read-only triangle walk uses strict C99. Reuse the three orientation results when the walk stops instead of classifying the terminal triangle with those same predicates again.

## Technical contract

- Borrow immutable vertex and triangle rows, using byte reads with checked C++ layouts. Preserve the per-walk SplitMix seed, modulo offsets, edge visit order, transition rule, outside decline, on-vertex decline, and returned edge neighbor. Do not alter the mutating topology path. No new arena requests.

## Acceptance

- Direct C99 differential checks against the original walk on an ordered grid, including boundary and vertex cases. Exact Windows and Linux captured/synthetic rows and statuses, scratch/flip peaks, and frozen solver hulls/probes. Compare isolated warm cap timing against `43cd373` and track cold and process memory separately if measured.

## Checks

- 100,000 ordered hits exact. 17,251 captured caps and 71 synthetics per platform exact, with unchanged scratch/flip peaks. ReleaseFast build/test 55/55; sixteen cold processes passed frozen hull and probe gates. Five of six warmed medians 3.8–7.0% lower; no general cold gain. [Details](../../bench/cdt-c99-surface.md#c99-triangle-walk).
