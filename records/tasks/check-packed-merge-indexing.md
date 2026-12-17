---
"id": "01a281ec-422a-737c-8c3e-c25a2949c458"
"name": "check-packed-merge-indexing"
"created_at": "2026-12-17T02:54:34.026Z"
"desc": "Validate packed merge capacity and use one bounded index decoder without changing pair order or ties."
"tags": []
"status": "done"
"priority": 0
"depends_on": ["tasks/arena-back-remaining-solver-stages"]
---
## Outcome

Reject unrepresentable packed matrix sizes before allocation. Decode each pair with the same bounded arithmetic in population and merge selection.

## Technical contract

Keep signed 32-bit packed indices and existing allocation-failure handling. Calculate counts and decode intermediates in wide arithmetic. Check allocator capacity before narrowing. Keep row-major lower triangle, first tie, score/range/RNG order and swap-back behavior. No matrix storage-policy change or optional threaded runtime validation.

## Acceptance

- Check zero/one hull, allocator limit, last supported hull count, first rejected count, and maximal input count without allocating a matrix.
- Check row boundaries across the former signed overflow and the largest index. Defined ordered merge output and finalization remain exact against `0787436`. Run targeted UBSan.

## Checks

- Capacity tests cover the integer and caller capacity limits. Tests decode both ends of all 65,535 supported rows and both sides of the former `8 * index + 1` overflow.
- Windows ReleaseFast/`znver4` ordered merge dump matches the prior library byte-for-byte (2,489 lines). Linux `x86_64-linux-gnu.2.36` / `znver4`, targeted merge UBSan at `-O1`, passes and matches the prior Linux dump. Optional standard-thread merge compile smoke passes; runtime and OpenMP validation deferred. Evidence: `build/bench/post-arena-correctness/{merge-windows,linux-ubsan}.log`.
- Combined active finalization digest `104a10564a2fc4a1` matches on both platforms. Six cold case rows and eight collision probes match per platform (`windows-cold.tsv`, `linux-cold.tsv`).
