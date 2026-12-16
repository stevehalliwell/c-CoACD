---
"id": "01a280d9-fb26-78e5-aeaa-612765a61c6b"
"name": "finish-cdt-cap-kernel-in-c99"
"created_at": "2026-12-16T21:54:58.982Z"
"desc": "Port the constraint driver and cap seam to strict C99 and retire the benchmark CDT overlay."
"tags": []
"status": "review"
"priority": 0
---
## Technical contract

- Drive the one-shot cap with C99 state and free functions. Preserve constraint input and LIFO order, fixed repair, adjacency pivots, cavity fill order, and prepared output scan. Keep error precedence, alignment checks, retries, arena reservation and transactional output semantics.
- Build the benchmark kernel from C99 source without generated headers, C++ runtime, or heap allocation. Retire the stager and private `-Dcdt-arena-overlay` build option. Keep the benchmark solver adapter, pinned production CDT, public API and upstream sources unchanged. Extreme-range behavior and production adoption remain separate.

## Acceptance

- Strict-C99 end-to-end contract check without a C++ link. All captured and synthetic cap replays exact on Windows/Linux, unchanged scratch and flip peaks, frozen Windows hulls and probes. Check optimized kernel dependencies, code and executable size, and warm/cold latency vs `e297720`.

## Checks

- Standalone C99 contract check passes on Windows and Linux. Optimized kernel IR has no allocator or C++ runtime declarations. All 17,251 captured caps and 71 synthetics per platform exact; arena and flip peaks unchanged. Windows ReleaseFast 77/77; sixteen cold processes match frozen hulls and probes.
- Remove generated headers and staging. Kernel code +297 B and benchmark executable +512 B vs last staged checkpoint. Contended frame wall slowed in both blocks while CPU fell; retest on an idle host. Exact allocation diagnostics vs pinned cut ordinary `new` requests by 98.2% on frame and 96.0% on teapot. [Measurements](../../bench/cdt-c99-surface.md#standalone-c99-cap-kernel).
