---
"id": "01a27e55-8c1e-7a26-935b-1d43925e57a7"
"name": "port-cdt-flip-loop-to-c99"
"created_at": "2026-12-16T10:11:05.374Z"
"desc": "Finish the C99 cap flip path: slot discovery, super-triangle decisions, fixed-edge checks, and LIFO scheduling."
"tags": []
"status": "review"
"priority": 0
---
## Outcome

Move the ordered flip loop to C99 so both geometry decisions and fixed-row writes use the same borrowed storage.

## Technical contract

- Keep CDT's edge slots, orientation/circle argument order, super-triangle case ordering, fixed-edge lookup during repair only, LIFO order, and shortage behavior. Borrow points, rows, fixed-edge table and stack. No allocation.

## Acceptance

- Strict C99 direct tests cover rotations, missing neighbors, accepted/declined flips, all super-triangle cases, fixed edges and stack shortage. Windows/Linux cap replay exact with unchanged scratch peaks. Measure code, warmed replay and exact cold runs against `7e4b575`.

## Checks

- 35 direct cases passed. 17,251 captured caps and 71 synthetics per platform exact with unchanged peaks. ReleaseFast build/test 60/60; sixteen fresh cold processes pass frozen hull and probe checks. Five of six paired warm medians improved with explicit slot branches; no cold gain. [Details](../../bench/cdt-c99-surface.md#c99-flip-loop).
