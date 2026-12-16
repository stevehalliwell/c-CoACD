---
"id": "01a27d7c-b96c-79b8-96e8-b76801c1f727"
"name": "measure-cdt-cap-arena-replay"
"created_at": "2026-12-16T06:14:15.660Z"
"desc": "Compare isolated pinned and arena CDT cap time on captured calls with exact ordered output."
"tags": []
"status": "review"
"priority": 0
---
## Outcome

Measure pinned vs fixed-arena CDT on captured cap calls, separate from diagnostic capture, allocation counting, and whole-solver timing.

## Technical contract

- Load and validate capture outside timing. Preallocate equal output spans for both backends. Reuse candidate scratch. Verify both backends against exact captured status and ordered rows before measuring. Keep allocation interposition, file I/O, and row comparisons outside timed runs.
- Time original capture order in same-process ABBA/BAAB blocks. Report wall-time distributions and paired medians per workload. This measures warmed cap batches, not fresh-process decomposition or process memory.

## Acceptance

- Run clean Windows benchmark on the public and private captures. Preserve the replay TSV contract, reject malformed files, and retain geometry and per-run timings only below ignored `build/`. State which backends and conditions were measured. Production stays pinned.

## Checks

- All 72 Windows timed batches across three captures and 24 Linux timed batches on the public frame passed status/count checks. Exact ordered rows matched before and after each capture's timed blocks. Truncated capture rejected by replay and timing commands. Timing also checked `--help` and missing input.
- Public frame: median of six paired block ratios was 1.47× on Windows and 1.34× in Linux Docker, arena vs pinned. Each block compares mean time of two batches per backend; these are not per-cap medians. Arena won all 24 paired blocks across both platforms. Linux batch ranges overlapped.
- Evidence: `build/bench/cdt-arena/timing/`. Warm cap batches only; no whole-solver latency, footprint, or collision-quality claim.
