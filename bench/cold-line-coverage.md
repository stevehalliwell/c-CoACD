# Cold-solve line coverage

Solver `37d8bbc`, serial Linux x86-64, GCC/gcov 11.5, `-O1 -DNDEBUG`. **3,755 distinct solver/API/dependency lines hit** across eight cold C++ API solves. The four geometry/search dependencies account for **2,100**. Their three built-in controls alone hit 2,054; adding the teapot body, lid, Spot, repaired Voron and Menger added 46 distinct dependency lines. This measures exercised code, not elapsed time or a minimal implementation.

| Component | Physical | Mapped by gcov | Hit at least once |
|---|---:|---:|---:|
| CDT headers | 6,152 | 1,061 | 800 |
| Bullet | 3,845 | 720 | 678 |
| QuickHull | 1,754 | 420 | 384 |
| nanoflann | 1,150 | 247 | 238 |
| **Four dependencies** | **12,901** | **2,448** | **2,100** |
| CoACD 2D Sobol | 62 | 17 | 16 |
| Other solver source | 6,141 | 2,182 | 1,573 |
| Public API | 793 | 282 | 66 |
| **All counted source** | **19,897** | **4,929** | **3,755** |

Physical counts cover `.cpp`, `.h` and `.hpp` under `src/`, `public/` and `3rd/cdt/CDT/include/`, including comments, declarations, and disabled code. Exclude CLI, tests, benchmark, standard library, and build tools. Mapped counts are distinct `(source path, line)` locations in the instrumented translation units; a header line counts once across all instantiations. Optimized-out code, uninstantiated templates and non-executable text can all lack counters. A hit means at least one gcov record for the line had a positive count; not every branch on that line necessarily ran.

**Where to inspect:** Bullet's `btConvexHullComputer.cpp` alone hit 553 lines. CDT's `Triangulation.hpp` hit 403; `KDTree.h` hit 47 of 154 mapped lines. CDT had 261 mapped-but-unhit lines; nanoflann had 9. Trace prerequisites and add a targeted case before proposing deletion. Neither line breadth nor hit frequency measures runtime cost.

**Scope check:** discard the benchmark's separate fixture qualification before each cold call, dump counters immediately after the call, and accumulate all solves in a fresh directory. The eight-case profile recorded eight `RunDecomposition` calls and zero standalone `PrepareMesh` calls. Cold in-call manifold checks are included. Three controls alone hit 3,633 lines in total; every one was also hit in the eight-fixture run. No warm solves, C ABI tests, failure-injection tests, optional preprocessing, or private meshes. This is a Linux coverage build, **not** Windows Zig release coverage: only the cube's ordered output hash matched the frozen Windows reports. Do not use these runs for latency or release parity.

## Reproduce

Use Python 3.9+, matching GCC/gcov with JSON support, Zig and a checked-out CDT submodule. Run at repo root on Linux x86-64. Stage public assets as described in [bench setup](README.md). Omit `--mesh` arguments for the controls-only check. Provide a new `--out` path each time; counters must not accumulate across experiments.

```sh
p=build/bench/perf/line-coverage-69
mkdir -p "$p"
zig build-obj bench/hash.zig -OReleaseFast -target x86_64-linux-gnu -fPIC -femit-bin="$p/hash.o"
python3 scripts/cold-line-coverage.py --hash-object "$p/hash.o" --out "$p/windowed" \
  --mesh tea-pot build/bench-assets/tea-pot.obj --mesh tea-lid build/bench-assets/tea-lid.obj \
  --mesh spot build/bench-assets/spot.obj \
  --mesh voron build/pamo-setup/public/voron-drive-frame-weld-pamo-s123-r1.obj \
  --mesh menger build/pamo-setup/public/menger-3-pamo-s1-g64.obj > "$p/windowed.json"
```

`windowed.json`: component totals. `windowed/lines.json`: per-file counts and exact hit / mapped-but-unhit line numbers. `windowed/cases.tsv`: fixture and output records. Gcov's compressed per-translation-unit reports remain beside the objects for inspection. Keep raw reports local.
