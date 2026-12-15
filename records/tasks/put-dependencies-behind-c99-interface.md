---
"id": "01a27ae2-9bcc-76ad-b610-58788f1acf47"
"name": "put-dependencies-behind-c99-interface"
"created_at": "2026-12-15T18:06:41.100Z"
"desc": "Route production dependency calls through one private C99 interface"
"tags": []
"status": "review"
"priority": 0
---
## Outcome

Core call sites call private `src/deps.h` operations using C99 structs and functions instead of calling vendored algorithms directly. Start from the [dependency surface audit](../../bench/dependency-surfaces.md).

## Technical contract

- One C++ implementation file per vendor (`deps_cdt.cpp`, `deps_bullet.cpp`, `deps_quickhull.cpp`, `deps_nanoflann.cpp`), with C linkage declared in `deps.h`. No `deps.c` forwarding layer.
- Move direct native kernel calls behind the seam: one projected cap, one ordered hull with the existing numeric rules, or one point-pair distance / two-way face-score pass. Keep the first-party Sobol primitive inline and preserve draw order. Leave optional integrations unchanged in this pass.
- Keep existing core geometry and worker ownership. Borrow input rows for the call. Write ordered output into caller-owned arrays; use a growth callback only when capacity runs out. No extra input buffer, allocator reset beneath a live result, or per-edge, per-face, or per-neighbor ABI call.
- Preserve error/empty behavior, ordered vertices and triangles, RNG progression, and public C99 usage. No vendor port or algorithm substitution. Keep concrete QuickHull workspace storage and score backing layout for the [type cleanup](remove-leaked-dependency-types.md).

```c
int triangles[32][3];
deps_output out = {triangles, 0, 32, NULL, NULL};
deps_status result = deps_cdt_cap(xy, point_count, edges, edge_count, &out);
/* Check result before reading out.size triples. */
```

## Acceptance

- `deps.h` compiles standalone as strict C99 and exposes no C++ or vendor types. All in-scope production calls use it; list explicitly deferred type references. Test/probe oracles may still call vendors directly.
- Frozen ordered outputs match. Check Debug/ReleaseFast native tests and C99 static/shared calls. Compare cold runs with a clean baseline before claiming a latency effect.

## Checks

- Strict-C99 `tests/check_deps_c99.c` calls every adapter. Covers fixed/growing output, padded input rows, capacity failure, empty results, and known distances. Debug and ReleaseFast tests 20/20 each; install 12/12. Installed headers and all 14 Windows DLL exports unchanged.
- 12/12 frozen outputs exact, including prepared/scored-cut comparisons. CLI cube output exact in `ch` and `box` modes with decimation and extrusion enabled. Cold timeline stage/build/render works with the moved score hook.
- No explicit vendor calls remain in solver stages. `hull_workspace.h` still includes QuickHull for embedded worker storage. `cost.h` still owns concrete score backing. Optional integrations unchanged and untested here.
- Initial serial ReleaseFast ABBA against `cedb6e0`: 12/12 timed outputs exact. Menger and Body ranges overlapped; baseline varied. No speed claim. Local logs in ignored `build/bench/deps-c99/`.
