---
"id": "01a28292-d5dc-7f94-bc73-df83fe373efa"
"name": "compare-live-kd-leaf-distance-gate"
"created_at": "2026-12-17T05:56:30.812Z"
"desc": "Count ordered KD query work and test refreshing the leaf cutoff after insertion against exact neighbors and clean serial latency."
"tags": []
"status": "done"
"priority": 0
"depends_on": ["tasks/profile-merge-score-components"]
---
## Outcome

Test whether refreshing the KD leaf cutoff avoids enough useless insert attempts to make ordered queries faster.

## Technical contract

- Baseline `7a1bfb8` (same solver as `de99e87`). Count branch visits, leaf visits, point tests, insert attempts, stale attempts and moved result rows in a rotating 1-in-127 sample of merge scoring queries. Use counts only, not diagnostic timings.
- Build a separate clean candidate. Keep the cutoff in a local and refresh it only after `kd_insert`; do not change distance arithmetic, traversal, neighbors, ties or layout. When the old cutoff is stale, an excluded distance could only have called `kd_insert` and left an already full result unchanged. The sentinel remains unchanged until the result fills.
- Keep both probes under ignored `build/`. No production adoption, peak target, allocator change, or optional threaded runtime on attribution alone.

## Acceptance

- Match ordered IDs and distance bits in the score suite and the frozen solver digest/fit/probe cases. Compare diagnostic query counts with the earlier profile. Exercise cold runs on Windows serial `znver4` ReleaseFast; use clean interleaved timing only after exactness.
- Compare wall and process CPU separately. Treat a small or inconsistent change as inconclusive; no speed claim from avoided attempts alone.

## Result

Keep the existing leaf cutoff. Refreshing it removes 10.1–12.2% of sampled insert attempts, but did not deliver a repeatable clean speedup. The removed attempts were no-ops against an already full sorted result, not row moves. Menger's mesh-to-hull sample averaged 35.1 branch visits, 15.0 leaves, 80.2 point tests, 23.20 insert attempts and 60.6 shifted result rows per query. About 2.49 attempts per query were stale.

- Clean three-fixture run: teapot/frame/Menger cold wall medians −0.05% / −0.12% / −4.83%; process CPU −0.88% / −0.98% / −5.64%. Menger's two wall blocks were −3.85% and −5.22%. Host load snapshots 73% and 15%.
- Clean Menger-only repeat: 18,912.04 / 18,927.20 ms wall (+0.08%) and +0.33% process CPU. Wall block deltas −1.00% and −0.97%; CPU block deltas +0.09% and −1.76%. Different aggregation of interleaved runs can change the small effect's sign. Host load snapshots 29% and 27%. The initial large improvement did not reproduce.
- Separate phase-only Menger run: merge block deltas +3.57% and −3.73%, with partition +10.18% and +1.00%. Do not infer a steady gain from these diagnostics.

## Checks

- Windows serial `znver4` ReleaseFast candidate `test-deps-score build-bench` 16/16, including ordered neighbors/ties, scores, reuse, shortage and recovery. Frozen ordered hulls, fit and probes exact in clean and counting runs, including both Menger repeats.
- Counting build 7/7. All 79,177 sampled queries per corpus pass matched the isolated alternative in ordered IDs and squared-distance bits. Query counts match the previous profile, and sampled work totals repeat exactly. No production code, public API, scratch policy, Linux timing, or threaded runtime change.
- Evidence: `build/bench/kd-live-leaf-gate/{live-gate.patch,count-and-shadow.patch,kd-work.tsv,timing-summary.tsv,clean-cold/summary.json,menger-cold-repeat/summary.json,menger-phases/summary.json}`. Both patches apply independently to `7a1bfb8`.

## Next experiment

Use a small replay of captured mesh-to-hull trees and queries to compare candidates without whole-solve load swings. Start with moving fewer result rows in the ordered top-ten list; gate on exact IDs and squared-distance bits, then confirm useful gains in clean cold solves. Do not retest a no-op cutoff tweak as a production change.
