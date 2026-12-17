---
"id": "01a28246-de37-70ad-8e04-a6f4ab2c2e81"
"name": "measure-partition-hull-backing-overlap"
"created_at": "2026-12-17T04:33:32.215Z"
"desc": "Measure retained trial and ordered hull capacities at the partition peak before deciding whether to share storage."
"tags": []
"status": "done"
"priority": 0
"depends_on": ["tasks/release-solver-scratch-at-phase-boundaries"]
---
## Outcome

Measure whether trial QuickHull and ordered hull backing are worth sharing at partition high water.

## Technical contract

- Baseline `09a5af0`. Add tags for the four backing allocation sites in an ignored diagnostic source snapshot: trial retained/spill and ordered retained/spill. Record actual live bytes at the first overall requested-live peak within partition and immediately before its owners die. Report allocation requests and largest request per tagged site.
- Keep production sources, retention sizes, geometric decline, retries, and output ownership unchanged. No shared backing implementation or timing claim in this experiment.

## Acceptance

- Compare tagged and untagged builds on frozen teapot, Voronoi frame, and Menger. Match ordered hull hashes, fit, probes, ordinary counts and all phase payload rows. Repeat the tagged measurement.
- Quantify same-point co-resident backing and the in-place reuse ceiling under current retention limits. Keep peak attribution separate from OS peak and spill request size separate from kernel-used bytes. Use findings to recommend whether to prototype sharing.

## Result

Trial backing was 1,048,576 B at partition peak and exit on all three meshes. Both retained owners coexisted at each peak; neither kind of spill was live there or at exit. Since trial already reserved the larger slab, ordered retained capacity is the ceiling on savings from simply reusing it:

- Teapot: 539,392 B of 28,921,120 B peak (1.87%).
- Voronoi frame: 798,208 B of 91,283,744 B peak (0.87%).
- Menger: 1,013,248 B of 228,772,080 B peak (0.44%).

No trial spill allocations. Ordered spill requests were 1 / 3 / 8; largest was 1,078,784 / 2,177,280 / 6,172,672 B, respectively. Counts include any retries and first oversized reservations; these are not kernel high-water values.

Keep separate hull owners. Both retain at most 1 MiB per worker. Sharing can remove less than 1 MiB at each measured peak and would need to preserve two initial reservation/retry policies and decline-only fallback on one backing. Attribute the much larger partition peak before attempting another ownership change. No OS peak or speed claim from this diagnostic.

## Checks

- Windows serial `znver4` ReleaseFast, `-Dcount-cold-new=true -Dprofile-phases=true`, two fresh processes per variant and mesh, interleaved. Tagged build 7/7. Frozen ordered hashes, fit, probes, ordinary allocations by stage, and all phase live/peak rows exact. Tagged rows identical between repeats. No production changes; no new Linux or threaded validation.
- Evidence: `build/bench/hull-backing-overlap/{overlap.tsv,ordered-and-heap/summary.json,tagged-probe.patch}`. Patch applies to `09a5af0`; archived and built under ignored `build/`.
