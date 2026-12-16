---
"id": "01a28108-c4c9-7a62-a4b3-36c7aaace80f"
"name": "adopt-c99-cdt-cap"
"created_at": "2026-12-16T22:46:05.257Z"
"desc": "Adopt the ordered C99 CDT cap for static and shared production solvers, guard unrepresentable super-triangles, and remove the CDT submodule and duplicate benchmark solver."
"tags": []
"status": "review"
"priority": 0
---
## Outcome

Replace the final vendored library in the default solver. Keep the pinned CDT oracle available from a separate checkout for optional differential tests.

## Technical contract

- `deps_cdt_cap` calls the strict-C99 kernel in both static and shared builds. Retain lazy 256 KiB per thread, temporary scratch retry, transactional emit, and existing clipping, RNG, and retry policy. No pinned fallback.
- Reject a nonfinite seed before touching scratch or output; preserve pinned operations and order when the seed is representable. Keep strict C99 kernel, serial default, CLI, public headers, and 14 exports. Preserve CDT, Lenthe, and LLVM notices.
- Remove the submodule, duplicate benchmark solver, and stale build paths. Leave SI, optional hull backends, and other local kernels unchanged.

## Acceptance

- Exact pinned cap captures, ordered hulls and applicable collision probes. Invalid seed returns promptly without publishing state. Verify Debug/ReleaseFast, Linux and Windows, static/shared/CLI, installed headers/exports, and no vendor symbols. Pair fresh-process baseline and adopted solver measurements; keep timing and allocation diagnostics separate.

## Checks

- All 17,251 captures and 71 synthetic caps per platform matched. Windows Debug 60/60 and ReleaseFast with install 78/78. Linux 24 runtime checks and both UBSan builds passed. Frozen hulls, probes, CLI outputs, headers, and 14 public exports matched.
- Forty exact Windows cold processes vs pinned: wall −8.0% frame, −7.5% teapot, −3.9% Menger. Working-set and private-commit differences within 1.6%. [Measurements and build details](../../bench/cdt-c99-surface.md#production-adoption).
