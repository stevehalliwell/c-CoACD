---
"id": "01a28081-4c4f-7b00-bd1c-0d75bb28fb7f"
"name": "port-cdt-crossing-geometry-to-c99"
"created_at": "2026-12-16T20:18:07.055Z"
"desc": "Port constraint crossing interpolation and side classification to strict C99; skip determinants for segments unused by both axes."
"tags": []
"status": "review"
"priority": 0
---
## Outcome

Constraint distance tolerance, side classification, and crossing interpolation use strict C99. A crossing evaluates determinants only for segments that supply an output coordinate.

## Technical contract

- Keep the pinned shortest projection per axis (second segment wins ties), determinant arguments and magnitudes, interpolation grouping, and `5e-17 * sqrt(dx*dx + dy*dy)` tolerance. Remove staged C++ geometry helpers. No scratch or mutation changes.

## Acceptance

- Direct pinned comparison of crossing and tolerance bits; classify both sides of the tolerance. Cover same/mixed projection choices, ties and near-parallel intersections. Exact Windows/Linux cap capture and crossing synthesis; frozen Windows hulls/probes. Track code and warmed cap timings vs `d20554d`.

## Checks

- 120,000 direct crossings bit-exact; 80,255 use two determinants instead of four. Windows/Linux same-target tests pass, including both Linux arithmetic paths. 17,251 captured caps and 71 synthetics per platform exact, same scratch peaks. Windows ReleaseFast 65/65; sixteen cold processes pass frozen hull and probe checks.
- Staged CDT headers −122 lines, kernel code +280 B. No general latency change. Real captures have no inserted crossings. [Details](../../bench/cdt-c99-surface.md#c99-crossing-geometry).
