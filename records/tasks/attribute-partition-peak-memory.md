---
"id": "01a2824b-f773-791e-82e1-4823af530efd"
"name": "attribute-partition-peak-memory"
"created_at": "2026-12-17T04:39:06.355Z"
"desc": "Attribute peak live partition payload by allocation site and measure MCTS mesh pool retention at safe search boundaries."
"tags": []
"status": "done"
"priority": 0
"depends_on": ["tasks/measure-partition-hull-backing-overlap"]
---
## Outcome

Identify what owns the dominant live partition payload and which retention is worth testing next.

## Technical contract

- Baseline `fc26b7b` (solver unchanged from `09a5af0`). Attribute ordinary allocated payload by innermost allocation scope in an ignored diagnostic source snapshot. Capture concurrent totals at the first partition peak and just before partition exits. Record the allocation and search ordinal at peak.
- Inventory `MctsWorkspace::parts` vector payload at search entry, after tree evaluation, and at search return. Compare the currently used index range, inactive slots, and prepared trial/hull mesh storage. Allocation tags name origins; use the inventory to confirm current ownership where buffers move.
- Keep geometry, growth, reuse, and ownership unchanged. No production change, new allocator, or timing claim.

## Acceptance

- Match frozen teapot, Voronoi frame, and Menger ordered output, fit, probes, ordinary counts and phase peaks in untagged/tagged runs. Repeated diagnostic rows match and tagged peak bytes sum to the measured live peak, including untagged/ingress bytes.
- Name dominant allocations in bytes, distinguish inactive capacity from retained geometry required by current tree evaluation, and recommend a bounded next experiment. Do not claim all temporarily dormant memory can be freed without extra allocations.

## Result

MCTS trial-cut mesh buffers account for 77.0% / 91.3% / 91.4% of peak ordinary live payload in teapot / Voronoi frame / Menger order. At the exact peaks, no search was active. The last completed search's inventory reconciles those buffers byte-for-byte:

- Teapot: 22,265,856 B of 28,921,120 B, after search 20. Pool 21,872,640 B, trial pair 393,216 B.
- Voronoi frame: 83,361,792 B of 91,283,744 B, after search 5. Pool 81,788,928 B, trial pair 1,572,864 B.
- Menger: 209,190,912 B of 228,772,080 B, after search 53. Pool 206,045,184 B, trial pair 3,145,728 B.

The final-cut buffers, scoring, Clip/CDT backing, hull backing, and MCTS control rows account for the rest. MCTS control rows alone are 501,664 B at peak on each case. The triggering request was a solver-driver vector allocation for teapot and Menger, and a final-cut mesh allocation for frame; these were not the dominant retained payload.

With the first search unchanged, any between-search-only release leaves at least 25.55 / 76.88 / 204.23 MiB live, the observed first-search peaks. That caps overall peak savings at 2.03 / 10.17 / 13.95 MiB on these runs, even if later reuse has no cost. At first tree end the in-use index range had 11.81/43.44/119.38 MiB of sized mesh rows in 19.27/69.29/187.50 MiB of capacity. The range includes the borrowed-root slot and can include geometry not needed by all descendants; row bytes are not a necessary-live lower bound.

## Follow-up direction

Optimize clean solve time and make scratch lifetime explicit. Peak memory is context, not an acceptance target. Do not pursue the first-search mesh-growth replay or trim MCTS buffers just to lower peak.

- Rewind to a checkpoint after the last reader when another operation can reuse the backing. Release backing when its owning phase or solve is done. Never rewind an escaping result or a persistent cache. Check reuse and cleanup on success and failure.
- Partition scratch already releases before merge; merge-only scratch releases before postprocessing. MCTS can reuse its typed mesh buffers until partition ends. The CDT adapter's retained slab is still thread-local: cap topology is rebuilt per call, but the backing survives the solve. Inspect that lifetime before any new allocator or packing work.
- Judge any lifetime change on exact ordered output, failure/recovery, and clean cold and prepared/warm solve time measured separately. Do not trade fast reuse for a lower reported peak.

## Checks

Windows serial `znver4` ReleaseFast diagnostic build 7/7. Tagged and untagged `-Dcount-cold-new=true -Dprofile-phases=true` builds matched frozen ordered geometry, fit, probes, ordinary requests/bytes by stage, and every phase payload row. Two fresh runs per variant/mesh; attribution and inventories repeated exactly. Category totals match the peak and partition-exit payload byte-for-byte. No production changes or new timing, Linux, or threaded validation.

Evidence: `build/bench/partition-peak/{peak-summary.tsv,peak-by-allocation.tsv,final/summary.json,tagged-probe.patch}`. Patch applies to `fc26b7b`.
