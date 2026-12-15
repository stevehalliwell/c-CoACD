# CoACD project guidance

- `README.md`: public purpose, build, C99 API, and CLI. Keep work status out of it.
- `build.zig`: Zig 0.17; native solver is C++20. Default build is serial and requires manifold input. Optional OpenVDB repair is not in the default build.
- `public/coacd_c.h`: C99 configuration, mesh input, caller-owned hull output, and context lifetime. Keep that workflow usable. Exact ordered hull output is the default behavior to preserve; change signatures only when scope allows it.
- `src/process.cpp`, `src/mcts.cpp`, `src/clip.cpp`, and `src/cost.cpp`: partition/merge, cut search, clipping, and scoring. Check callers and ownership before removing code. Keep pinned CDT and vendored sources unchanged unless the task targets them.

## Build and check

- Initialize pinned CDT: `git submodule update --init`.
- Build/install locally: `zig build --release=fast -j4`.
- Test: `zig build test -j4` and `zig build test --release=fast -j4`. Includes strict C99 static/shared checks.
- Benchmark: `zig build bench --release=fast -j4 -- --help`. See `bench/README.md` for fixtures and verification.
- For a performance claim, compare clean serial builds in interleaved runs and verify ordered hull bytes. Separate preparation, cold solve, warm reuse, and output lookup. Keep wall time, CPU time, allocation counts, cumulative bytes, and peak memory distinct. Keep private inputs and raw reports under ignored build paths.

## Attendant

`.pi/attendant.tables` configures `records/tasks/` and `records/decisions/`. Load `/skill:attendant`, run `schema`, and read the relevant `.schema.md` and `.usage.md` before working with records. Use `query` or `search` to find records. Markdown is source of truth; `.attendant/` is generated.

`bench/perf-backlog.md`, `bench/perf-experiments.md`, and `reports/serial-core.html` remain historical sources. Do not adopt or rewrite them as Attendant records.
