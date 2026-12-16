---
"id": "01a27e1f-2cd7-783e-9ae5-cb27753a4b64"
"name": "port-cdt-orientation-to-c99"
"created_at": "2026-12-16T09:11:42.039Z"
"desc": "Replace cap orientation with strict C99 and remove the vendor C++ predicate header from the arena kernel."
"tags": []
"status": "review"
"priority": 0
---
## Outcome

Both live cap predicates use strict C99. Remove the candidate's dependency on the vendor C++ predicate header. Production CDT stays pinned.

## Technical contract

- Share the bounded expansion helpers with the existing C99 in-circle predicate. Preserve orientation determinant bits, stable expansion term order, explicit FMA/Dekker selection, and all adaptive exits. Keep line classification, segment interpolation and topology in their existing order.
- Separate the common filter from stack-backed refinement. Compare an error-bound-first filter to the pinned branch order; keep changes only if exact and measured.

## Acceptance

- Same-target bit tests on ordinary, translated, nearly collinear, exact collinear and tolerance-boundary coordinates. Exercise all four exits and both product-tail paths. Check classified orientation and ordered constraint repair.
- Same-platform captured and synthetic caps, frozen cold outputs, and probes stay exact. Report optimized code size and paired warm cap timings against `8f35786`, separately from any cold solver measurement.

## Checks

- 150,006 orientation inputs bit-exact from C99 and C++ callers; tolerance boundaries and all four exits checked. Windows Debug and ReleaseFast, Linux UBSan Dekker and FMA passed. Include trace has no vendor predicate header.
- 17,251 real caps and 71 synthetic cases per platform exact. Four frozen hulls and eight probes passed. Arena/default Windows build/test 49/49.
- Error-bound-first won 14/18 paired blocks against the sign-first C99 filter. Against `8f35786`, warmed cap medians 5.0–11.6% lower; optimized kernel code 31,639 → 31,820 B. Sixteen exact cold processes across two public meshes show lower median wall and CPU with overlapping raw ranges. See [C99 cap surface audit](../../bench/cdt-c99-surface.md#c99-orientation-predicate-checks).
