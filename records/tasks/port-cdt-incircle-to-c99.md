---
"id": "01a27df5-db68-7ba5-a549-51e761feb2af"
"name": "port-cdt-incircle-to-c99"
"created_at": "2026-12-16T08:26:34.216Z"
"desc": "Replace cap in-circle predicate with strict C99, preserving adaptive and exact arithmetic and measuring its hot path."
"tags": []
"status": "review"
"priority": 0
---
## Outcome

The benchmark cap uses a C99 in-circle predicate instead of the vendor C++ expansion templates. Keep production and orientation predicates unchanged.

## Technical contract

- Keep the pinned double fast, adaptive and exact stages. Preserve arithmetic grouping, error bounds, stable expansion ties, explicit FMA vs Dekker choice and determinant bits on the same compiler target. Retain Lenthe's notice.
- Use bounded stack arrays, no allocator or C++ runtime in the C predicate. Inline the fast filter; keep expansion work off the normal path.

## Acceptance

- Strict C99 test compares determinant bits against pinned CDT on ordinary, nearly cocircular, exact cocircular and mixed-scale inputs. Exercise FMA and Dekker. Verify that the adaptive and exact stages ran.
- Match captured and synthetic cap statuses and ordered rows on Windows and Linux. Check frozen cold hulls, probes and adapter tests. Compare warmed cap batches and code size against `d48928a`; do not infer cold speed from warm results.

## Checks

- 150,000 determinant inputs bit-exact through the C99 and C++ callers. All four exits observed. Windows Debug and ReleaseFast, Linux UBSan Dekker and FMA passed.
- 17,251 real cap replays and 71 synthetic cases per platform exact. Four cold frozen Windows hulls and eight probes passed. Arena and default Windows build/test 49/49.
- Kernel code 42,218 → 31,639 B. Warmed cap medians 5.9–8.9% lower in two interleaved runs. Sixteen cold processes across two public meshes stayed exact; ranges overlap. See [C99 cap surface audit](../../bench/cdt-c99-surface.md#c99-in-circle-predicate-checks).
