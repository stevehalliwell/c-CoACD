---
"id": "01a28261-bd30-786c-865b-a63ad6343449"
"name": "scope-cdt-scratch-to-partition-worker"
"created_at": "2026-12-17T05:02:53.232Z"
"desc": "Give CDT retained cap scratch to the partition worker. Reuse between caps and release at partition exit."
"tags": []
"status": "done"
"priority": 0
"depends_on": ["tasks/release-solver-scratch-at-phase-boundaries","tasks/attribute-partition-peak-memory"]
---
## Outcome

Reuse CDT cap backing across clips in one partition worker. Release it with the worker on success or failure. No thread-lifetime scratch retention.

## Technical contract

- `ClipScratch` owns a separate lazy 256 KiB CDT block. The private cap adapter borrows that workspace. Each prepare starts with fresh cursors; prepared topology survives until emit or failure. CDT backing never overlaps live Clip rows. Retain existing retry sizes, spill cleanup, and statuses.
- Preserve the grow callback's reentry behavior. If a callback reenters with the same workspace, it gets call-local scratch. The existing private C cap entry without a workspace uses call-local scratch. C99 kernel and installed API stay unchanged.
- Output remains separately owned and valid after scratch reset or release. No new arena, pooling, peak target, SI change, or optional threading runtime validation.

## Acceptance

- Adapter checks cover lazy allocation, reuse, independent owners, same-workspace reentry while retained topology is borrowed, transient growth, failure recovery, and output after release.
- Compare with `52759d6` (solver from `09a5af0`): exact frozen ordered geometry, fit/probes, directed cache/RNG and finalization; Windows Debug/ReleaseFast and Linux serial smoke. Check one warmed block reused per owning worker, no alloc churn per cap, and a 256 KiB release at the serial partition handoff when initialized.
- Compare clean serial cold and prepared/warm solve times separately using interleaved runs. Report noise and remaining uncertainty; counted builds never supply timing claims.

## Result

`ClipScratch` owns `deps_cdt_workspace`. The adapter gets the workspace explicitly from the cap call. A cap rebuilds scratch state from the start without clearing the whole block. The owner releases its backing before merge in the serial solver. Same-workspace reentry and the standalone entry use local backing; neither can overwrite borrowed topology. No thread-local CDT scratch remains.

## Checks

- Windows ReleaseFast test/install/bench 102/102, Debug 82/82. Linux ReleaseFast install/build-bench 20/20, installed strict C99 smoke, adapter UBSan. Installed headers and 14 Windows export names/ordinals match.
- Frozen ordered hulls, fit, probes, directed prepared/cache/RNG, nondefault runs, and active finalization match. Linux six cases and eight probes match. Adapter checks empty/lazy, separate owners, same-workspace nested triangle while a square uses the retained slab, shortage recovery, large retry, and output after release.
- Counted fresh runs on teapot/frame/Menger match ordinary requests and cumulative requested bytes per stage. Pre-release partition live bytes match; the candidate releases an additional 262,144 B before merge on all three, as expected for one initialized slab. No peak target.
- Clean Windows serial `znver4` ReleaseFast, two ABBA/BAAB blocks. Cold wall medians +0.68%/+0.55%/+6.93%, whole-process CPU +2.74%/−0.49%/+7.01% in teapot/frame/Menger order. Menger cold wall +11.72%/+0.71% by block; Menger-only two-block repeat −1.19% overall (−0.22%/−1.28% by block), CPU −0.81%. The first Menger result did not reproduce. Host CPU load snapshots 35–42% for cold runs; no sustained speed or regression claim.
- Separate clean prep/cache blocks on teapot/frame: prep +1.08%/+1.47%, prepared +0.26%/+0.42%, warm cached +1.06%/+0.92%. Ordered output, touched ranges, and cut search/reuse counts exact. Host snapshots 37–43%. No new Linux or Menger prepared/warm timing; optional threaded runtime still deferred.

Evidence: `build/bench/cdt-worker-scratch/`, including `release-payload.tsv`, `directed.log`, `clean-cold/summary.json`, `menger-cold-repeat/summary.json`, and `clean-warm/*-medians.tsv`.
