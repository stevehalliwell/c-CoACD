---
"id": "01a28638-3b4f-704d-b1f1-b73251eee2c1"
"name": "profile-triangle-bvh-build-stages"
"created_at": "2026-12-17T22:56:01.871Z"
"desc": "Attribute remaining merge BVH build cost after the last-hit hint. Separate triangle row preparation, bounds reduction, and median selection."
"tags": []
"status": "review"
"priority": 0
"depends_on": ["tasks/test-triangle-bvh-last-hit"]
---
## Outcome

Choose the next build optimization from production evidence after the last-hit hint. Do not change the builder in this checkpoint.

## Technical contract

- Stage isolated diagnostics from `edafa88`. Time whole build and query passes in a coarse build, and row preparation, bounds reduction and `nth_element` separately in a detailed build. Compare coarse vs detailed build overhead; do not treat detailed times as clean solve timings.
- In a separate count build, count triangle rows, bounds reads, median splits and comparator calls by direction. Preserve all score and hull behavior. No production instrumentation or new public interface.

## Acceptance

- Exact adopted output, fit, probes and native Box3D for diagnostic builds on teapot, frame and Menger. Reconcile both direction counts and phase coverage. Report time vs work attribution separately, including host contention.
- Recommend one next experiment based on measured work. Preserve scratch lifetimes and baseline score as separate constraints for any adoption.

## Checks

- Nine Windows serial ReleaseFast diagnostic solves passed exact ordered OBJ, hull hash, fit, probes and native Box3D checks. Both directions' tree counts match the hint profile. Node counts reconcile with split counts in every case.
- Median selection took 64–67% of detailed build time across the three fixtures; bounds scans took 20–21%, and row preparation 1.8–2.3%. The detailed clocks add overhead: Menger's large-target build was 2,409.60 ms detailed vs 1,996.51 ms coarse. Host CPU sampled at 93.6–98.7%; treat the times as attribution only, not clean timing or a comparison to the pre-hint build.
- The large-target direction made 93–99% of median comparisons. On Menger it built 817 trees (largest 65,496 triangles), with 181,681,476 median comparisons, 74,742,772 bounds-row reads, and 5,808,054 input triangle rows. Prioritize that direction over small hull trees or reserve work.
- Next experiment: cache centroid keys so median comparisons stop recomputing two midpoints per comparison. Preserve midpoint arithmetic, axis choice, triangle-ID ties, and row partition order. Measure extra scratch and row traffic as well as comparison work; a lower arithmetic count alone does not establish a build or solve speedup. Leave tree reuse and scoring changes out of that experiment.
- Evidence: `build/bench/triangle-bvh-build-profile/{stage.py,run.py,runs/summary.json}`. Production builder unchanged.
