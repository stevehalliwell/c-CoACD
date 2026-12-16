---
"id": "01a27da8-5fe7-7dfc-a89b-9287b842b70b"
"name": "port-cdt-id-partition-to-c99"
"created_at": "2026-12-16T07:01:56.327Z"
"desc": "Replace the cap candidate median selector with an exact strict-C99 ID partition and compare against the current arena."
"tags": []
"status": "review"
"priority": 0
---
## Outcome

Replace the cap candidate's generic `portable_nth_element` with a strict-C99 median partition over point IDs. Do not change the pinned solver.

## Technical contract

- Preserve the reference's full ID permutation, including ties, sorted short ranges, pivot movement, and early exits. The median alone is not the contract. Use the existing BFS queue and geometry unchanged.
- Borrow point coordinate bytes, read doubles with `memcpy`, and specialize by axis without callbacks. Compile the same code as C99 in the direct test and inline it in the staged C++ kernel. Retain LLVM license and upstream source pin.
- Compare warmed recorded caps against the previous C++ arena, not pinned vendor allocation overhead, to isolate this slice. No gain claim without paired results.

## Acceptance

- Match complete permutations and guard bands on exhaustive short tie patterns and larger shuffled/sorted cases, on Windows and Linux. Match captured ordered caps and synthetic constraints, plus frozen cold solver outputs and probes. Report code size and isolated timing separately.

## Checks

- 284,579 direct permutation checks on Windows and Linux; zero Linux UBSan failures. 15,694 Windows and 1,557 Linux real cap replays, plus 71 synthetic cases per platform, exact. Four Windows frozen cold cases exact; eight probes passed. Windows default and arena adapter tests passed.
- Code sections 44,304 → 43,007 B. No repeatable warmed cap speedup against `ad75809`; used scratch unchanged. See [C99 cap surface audit](../../bench/cdt-c99-surface.md#c99-id-partition-checks).
