---
"id": "01a27d2c-5ee4-7237-bf22-cef80d2046ba"
"name": "adopt-arena-quickhull"
"created_at": "2026-12-16T04:46:29.604Z"
"desc": "Use fixed-arena float QuickHull for production trial hulls; retain the vendor as a test oracle."
"tags": []
"status": "review"
"priority": 0
---
## Outcome

Use the [validated arena port](compare-arena-quickhull-with-vendor.md) for production trial hulls. Keep the vendor implementation as a test oracle only.

## Technical contract

- Keep `Model::ComputeCH` and its private `deps_quickhull` seam. Use strict-C99 prepare/emit, with a lazy 1 MiB slab per worker and temporary scratch for large calls. Size output rows from prepared counts, outside the kernel. Do not treat allocation failure as a geometry decline.
- Keep float predicates, ordered rows, local ordered-hull fallback on `DEPS_NO_RESULT`, CLI, public APIs, and CDT unchanged. No production vendor switch or vendor fallback.

## Acceptance

- Check ordered rows and status against the vendor; exercise scratch retry, output exhaustion, and worker reuse. Run Windows Debug and ReleaseFast, optional hull checks, and Linux tests.
- Verify static/shared API, installed headers and exports, CLI bytes, and no vendor objects in shipped binaries. Check the default benchmark against frozen full and cold workloads and existing collision probes.

## Checks

- Windows ReleaseFast test/install/benchmark build 52/52 steps. Debug 37/37; experimental hull build 39/39. Vendor oracle matched 4,108 direct cases; adapter matched 2,000 fresh-vendor cases. Also checked a 70,000-row transient scratch retry, worker reuse, and short output with no row writes.
- Default benchmark matched six full and six cold frozen workload outputs. All 12 existing collision probes passed. Windows tetra and decimated/extruded teapot CLI outputs match vendor builds byte-for-byte (OBJ and WRL).
- Linux x86-64 install and benchmark build 17/17. Ran all 13 test executables under Linux: 12 passed, including the QuickHull oracle and adapter tests. `check_score_contract` reported the same two failures on unmodified `c40f03b`; no score changes here. Linux CLI tetra OBJ/WRL exact.
- Windows and Linux installed headers and 14 public exports unchanged. No vendor QuickHull object in the installed archives or vendor QuickHull symbols in the shared libraries. Linux no longer exports 58 old implementation symbols. Logs: `build/bench/quickhull-arena/adoption/`.
