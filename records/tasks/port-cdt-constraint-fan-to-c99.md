---
"id": "01a28057-38af-7ea5-9d08-aae5e77792a3"
"name": "port-cdt-constraint-fan-to-c99"
"created_at": "2026-12-16T19:32:09.519Z"
"desc": "Port clockwise constraint start and adjacency fan reads to C99 and measure reuse of shared determinants."
"tags": []
"status": "review"
"priority": 0
---
## Outcome

Constraint insertion uses strict C99 to check for an existing edge, find the first crossed triangle, and pivot the incident triangle. Remove staged C++ helpers no longer called.

## Technical contract

- Borrow the current triangle and point spans. Keep clockwise order, existing-edge precedence, same determinant arguments and tolerance, left-first magnitude tie, on-edge split choice, and no-result decline. No storage requests. Measure reusing previous side results before retaining it. Keep production and vendor pristine.

## Acceptance

- Direct pinned differential covers closed fans, rotated slots, existing edges, near-line ties and declines. Exact Windows/Linux replay with unchanged scratch peaks; Windows solver frozen hulls and probes. Measure staged lines, optimized kernel code and clean paired warm batches against `27179a5`.

## Checks

- 161,376 pinned queries, 240 edges, and 24 pivots match. Exact 17,251 captures and 71 synthetics per platform, unchanged scratch peaks. ReleaseFast build/test 61/61; sixteen cold processes match hulls and probes.
- Keep the initial triangle existing-edge shortcut; drop determinant caching and indexed existing-edge slot lookup. Five of six paired warm medians 1.3–3.1% lower. No general cold gain. [Details](../../bench/cdt-c99-surface.md#c99-constraint-fan).
