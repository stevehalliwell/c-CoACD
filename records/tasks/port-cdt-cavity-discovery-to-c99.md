---
"id": "01a28099-cd9a-7cdc-9179-be8da37c543a"
"name": "port-cdt-cavity-discovery-to-c99"
"created_at": "2026-12-16T20:44:53.018Z"
"desc": "Port the ordered constraint cavity walk, boundary bookkeeping, and handoff into retriangulation to C99."
"tags": []
"status": "review"
"priority": 0
---
## Technical contract

- `cdt_cavity_discover` borrows immutable point and triangle rows after the initial fan intersects a constraint. It fills the reusable triangle list, left/right chains and outer-edge table in existing order. Return the endpoint or the first fixed-edge crossing and its split coordinates. Never grow or mutate topology from discovery.
- Preserve arena growth and failure order, fixed-edge precedence, hanging-edge marking, on-line endpoint selection and caller repair order. Leave initial fan, endpoint pivots, triangle reuse and production adoption unchanged.

## Acceptance

- Strict-C99 checks for ordered strip walks, rotated slots, on-line truncation, fixed crossing, hanging boundary and arena short spans. Windows/Linux exact capture and synthetic replay with unchanged scratch peaks; Windows frozen cold hulls and probes. Compare staged lines, optimized kernel code and paired warm/cold timing to `9c81485`.

## Checks

- 729 rotated walks and 1,168 short spans pass. 17,251 captured caps and 71 synthetic cases per platform exact; arena and flip peaks unchanged. Windows ReleaseFast 67/67; sixteen fresh cold processes pass frozen hulls and collision probes.
- Staged CDT headers −176 lines; optimized kernel code −366 B. Executable size unchanged. No repeatable latency change. [Measurements](../../bench/cdt-c99-surface.md#c99-cavity-discovery).
