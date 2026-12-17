---
"id": "01a28126-77ae-75d4-ad28-0682987f85d9"
"name": "convert-clipping-to-explicit-scratch"
"created_at": "2026-12-16T23:18:31.598Z"
"desc": "Move Clip temporaries and lookup tables to plain state and explicit scratch. Preserve ordered cap and child output."
"tags": []
"status": "needs-refinement"
"priority": 0
"depends_on": ["tasks/simplify-mesh-validation"]
---
## Outcome

Convert `Clip` to plain state and explicit scratch in small slices, starting with source-vertex remapping. Preserve first-match border IDs, cap rows, and ordered children. Measure the existing maps before revisiting the previously slower flat cap table.

## Pickup

- First candidate: replace the lookup-only `std::pmr::map<int, int>` for source vertex IDs with a sparse flat lookup. It is distinct from the flat post-cap border remap already shipped in experiment 16. Keep edge and cap maps unchanged at first. Avoid a fresh dense table per clip.
- Exact count-only replay, teapot/frame/Menger: 270/13/387 nonempty maps in 5,974/1,710/24,318 clips; peak 349/1/444 entries. Median nonempty occupancy 7.15%/0.021%/0.95%. Even a lazy dense table would initialize 1.18/0.37/24.71 MB of cumulative payload. No latency or live-memory claim. Evidence: `build/bench/local-cleanup/clip-lookup/`.
- Preserve the first tolerance match in `InternBorderPoint`, explicit on-plane edge overwrites, both output meshes and the updated plane. Compare direct clipping results and frozen solver output. Keep exhaustion distinct from a geometric decline.
