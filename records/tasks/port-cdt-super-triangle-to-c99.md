---
"id": "01a280aa-63cb-7149-961c-19158db83bba"
"name": "port-cdt-super-triangle-to-c99"
"created_at": "2026-12-16T21:03:00.043Z"
"desc": "Port cap bounds and super-triangle geometry to C99, combining bounds with input validation if exact and no slower."
"tags": []
"status": "review"
"priority": 0
---
## Technical contract

- Compute bounds from borrowed XY, keeping the last equal coordinate including signed zero. Generate seed vertices in ID order with pinned arithmetic, radius floor, and rounding recovery. Hand the same box to the bulk scheduler. Keep topology creation, allocation order, and production selection unchanged.
- Test a combined bounds/finite-input scan against `dcce927`. Preserve input validation, error precedence, output/usage transaction and scratch growth.

## Acceptance

- Check strict-C99 bounds and seed bits against pinned CDT, including signed-zero ties, tiny boxes and large finite centers that need radius growth. Check non-finite rejection. Require Windows/Linux cap replays, unchanged scratch peaks, and frozen cold hulls/probes. Compare kernel code size and paired warm and cold latency to `dcce927`.

## Checks

- 50,009 bounds and seed triples match pinned bits. Six non-finite cases rejected. Ordered cap replay unchanged for 17,251 captures and 71 synthetics per platform. Windows ReleaseFast 69/69; sixteen cold processes match frozen hulls and probes.
- One input scan removed; no measured latency gain. Staged headers −86 lines; optimized kernel +102 B. Executable size and scratch peaks unchanged. [Measurements and inherited extreme-range limit](../../bench/cdt-c99-surface.md#c99-bounds-and-super-triangle).
