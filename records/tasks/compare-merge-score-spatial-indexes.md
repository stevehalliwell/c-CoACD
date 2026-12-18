---
"id": "01a28320-d495-7c0c-9bd8-40f8e4c7548d"
"name": "compare-merge-score-spatial-indexes"
"created_at": "2026-12-17T08:31:36.597Z"
"desc": "Compare current KD merge scoring with a sample-point BVH and direct triangle BVH. Judge output by measured collision quality and Box3D compatibility, not ordered hull equality."
"tags": []
"status": "done"
"priority": 0
"depends_on": ["tasks/compare-kd-leaf-row-view"]
---
## Outcome

Decide whether a different merge scorer yields faster Box3D-usable convex decompositions at acceptable collision fit. Output bytes, hull order and tie order need not match. This is a spike, not a production adoption.

## Technical contract

- **KD control:** Current sampled, ordered 10-NN merge scorer at `ed0f7e1`.
- **Sample-point BVH:** Flat AABB nodes over the same target samples. Exact top ten by squared distance, with deterministic ties independent of KD order. Reuse the incumbent face evaluator and reduction. Check neighbor distances against exhaustive samples.
- **Triangle BVH:** Flat AABB nodes over target triangles. Directed sampled queries measure closest target-triangle distance without sample-face lookup. Check nearest distances against exhaustive triangles. Keep source query sampling in both directions, including the second pass's inherited max. Keep the volume term. This changes the score, not just the index.
- Override merge scoring only. Keep partition/MCTS scoring, distance gate, sample generation/seed, merge policy, caps, finalization, and public interfaces. Do not skip incumbent sample generation in the first pass; count it in all solve times.
- Each candidate uses the caller's retained byte block and aligned row spans, with no per-node or per-query heap allocations. Reserve before borrowing. Build/query one direction at a time where possible; rewind to the mark after its last reader, including failure. Do not retain tree references across directions or pairs. Release at score scratch owner end. Return shortage distinctly; no hidden KD fallback.

## Acceptance

- Same frozen inputs/caps on teapot, Voronoi frame and Menger. Hard gates: finite closed outward convex hulls within configured caps, expected available rays, and actual pinned Box3D hull creation, enclosure, and static/dynamic attachment. Teapot includes clear mouth and blocked bottom in both ray implementations. Frame and Menger have fit and native checks, not fixture-specific rays in this pass.
- Record missed/excess surface RMS and p95, hull count, total vertices, and native cooking changes. Compare to KD, report all deltas, and leave quality trade-offs for review. No new fit tolerance implied. No required equal ordered hash for candidates.
- One preflight per fixture/backend; then one forward/reverse fresh-process block per fixture with all three builds, serially. Report solve wall time, whole-process CPU, and separate diagnostics for index build, queries and arena capacity/reuse/shortage. Do not rank failures on speed. Use a separate repeat only if required to resolve a result.
- Retain sources, raw logs and exported hulls under ignored `build/bench/merge-score-spike/`. Deliver an offline HTML comparison. No production change, SI conversion, or downstream project edit.

## Shared base and ownership

- Base `ed0f7e14b902e92fe14ba8785a1581217e087b54` plus ignored `shared-overlay.patch`. `shared-inventory.json` pins all shared source and runner hashes. No base commit required.
- Two separate Herdr workers and worktrees. Each owns the backend and its tests under `bench/probes/merge_score_spike/` only; baseline overlay paths otherwise frozen. No worker commits or production integration. Coordinator collects patches and runs serial comparisons. Retain worktrees and evidence for review.
- Shared `compare.py` uses existing pin validation, solver and Windows process meter. `box3d-probe.cpp` builds against downstream Box3D `c49bcc63b0a4adabab43042cdcafd6cf9d5cedf3`. Native engine checks only, not downstream cooked-blob round trip.

## Checks

- Control `test-deps-score build-bench` 16/16. Three frozen controls match production ordered hulls, fit and probes with the common seam. Box3D cooks and attaches all three controls; expected teapot rays pass. Deliberately wrong teapot ray expectation fails.
- Evidence: `build/bench/merge-score-spike/{run-plan.md,shared-inventory.json,control-validated-build.log,control-validated-smoke/summary.json,box3d-wrong-probe.tsv}`.

## Results

- 9/9 preflight and 18/18 clean runs passed finite closed convex outward hulls, `8 × 32` caps, Box3D enclosure and static/dynamic attachment, and frozen forward probes. Supplementary reverse bottom rays started inside a hull; Box3D ignored initial overlap on all arms, including KD. No reverse gate qualified.
- Sample BVH matched ordered hulls and fit. Wall was +4.32% / +3.12% / +8.05% vs KD (teapot / frame / Menger). Do not advance based on this block.
- Triangle BVH wall was −20.15% / −0.52% / −27.65%; whole-process CPU −20.62% / −3.21% / −27.71%. Teapot uses forward rays only. Frame wall difference inconclusive. Teapot and frame fit identical. Menger missed RMS/p95 −4.08%/−0.27%; excess RMS/p95 +1.30%/+5.51%. Eight hulls; exported/cooked vertices 255/253 to 253/252.
- Both arenas passed exact capacity, one byte short with rewind and unchanged output, and backing reuse. Sample: 1,908 exhaustive neighbor checks. Triangle: 15,512 distance comparisons and 78 pairs against independent long-double exhaustive scoring.
- Separate diagnostic builds matched all nine corresponding clean outputs. Menger triangle query/reduce 8.18 s to 3.73 s; build 0.66 s to 1.70 s; retained index backing 3,385,592 B to 5,765,104 B. Triangle changes merge decisions and scored two extra pairs. These times are not clean solve medians.
- Keep KD. Triangle merits broader collision-fit review before an adoption decision. No production or downstream change.
- Deliverable: `build/bench/merge-score-spike/report.html` (offline browser, mobile, no-JS, print and no network requests checked). Raw results: `consolidated.md`, `central-comparison/summary.json`, `diagnostic/runs/summary.json`, `central-reverse-rays/`, and `results/` under the same directory.

## Holdout quality before adoption

- Reused the exact clean KD, triangle BVH, and native Box3D binaries. One fresh solve per arm on the tea lid, Spot, second Voronoi frame, and four anonymous Workbench meshes. Fixed settings, no timing claim. Do not change production until quality review.
- 14/14 solves passed convexity, closure, caps, native hull cooking, enclosure, and static/dynamic attachment. Tea-lid knob/clearance and Spot leg/underbody rays passed both probe implementations. No prescribed rays on the other five inputs.
- 6/7 new OBJ pairs byte-identical. One anonymous holdout changed: missed RMS/p95 +2.78%/+3.59%; excess RMS/p95 +1.06%/+0.10%. Largest absolute change among these metrics 0.000392421 source AABB diagonals (excess RMS). Both use eight parts and 256 cooked vertices.
- Across both passes: eight of ten fixture inputs matched exactly. The [adoption record](adopt-triangle-bvh-merge-score.md) follows review of the anonymous holdout drift and Menger's +5.51% excess p95. The spike does not validate removing KD from partition/MCTS.
- [Local hull gallery](../../build/bench/merge-score-spike/holdout/report.html) under ignored `build/`, with both changed pairs. Browser verified offline including mobile, no-JS, and print. Reproduction: `build/bench/merge-score-spike/holdout/{manifest.json,run.py,runs/summary.json,browser.log}`.
- User approved adoption after holdout review. Production work: [adopt triangle BVH in merge scoring](adopt-triangle-bvh-merge-score.md).
