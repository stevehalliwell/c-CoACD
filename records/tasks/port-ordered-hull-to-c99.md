---
"id": "01a28126-77ae-7c6c-8b6d-797115fa6cc4"
"name": "port-ordered-hull-to-c99"
"created_at": "2026-12-16T23:18:31.598Z"
"desc": "Port the local ordered hull kernel to strict C99, keeping grid arithmetic, emission order, and scratch contracts."
"tags": []
"status": "done"
"priority": 0
"depends_on": ["tasks/convert-clipping-to-explicit-scratch"]
---
## Outcome

Convert the local ordered hull to strict C99. Preserve grid arithmetic, topology and emission order, short-span behavior, and the Ole Kniemeyer notice. Leave caller-owned storage policy outside the kernel.

## Result

- `src/deps_local_hull.c` replaces the C++ kernel. Same float grid, integer topology, rational comparison and ordered fan. Use portable 32-bit limbs for the wide product. Scratch preparation and exact-count emission contracts stay unchanged; no allocator calls inside the kernel.
- 268 direct fixtures match frozen ordered digest `d3d603eb5e5f3b25`. Exact-capacity, short/misaligned scratch, and short output tests pass. Linux strict C99 and UBSan pass. Windows stage-only teapot, frame and Menger hulls/probes match. Final Windows/Linux solver gates are in [the continuation plan](convert-dependencies-to-explicit-workspaces.md#conversion-results). No isolated speed claim.
