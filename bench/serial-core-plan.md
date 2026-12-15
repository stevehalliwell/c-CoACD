# Serial core pass

Branch `perf/serial-core`, dedicated worktree `D:/Repos/CoACD-serial-core`, base `c246d6f`. Offline HTML report requested. Checkpoint each reviewed slice. Do not merge or publish.

## Contract

- Preserve ordered hull bytes, quality, RNG, traversal, CLI options and installed C/C++ interfaces. Keep serial default. Keep third-party sources and optional features intact.
- Use caller evidence to delete work. Prefer borrowed arrays, plain data and explicit scratch lifetimes to owning conversion types. Reuse storage before adding a custom allocator. Never reset an arena under a live consumer.
- Separate input preparation, the cold solve, warm reuse, output lookup and validation. Compare uninstrumented serial builds in interleaved runs. Track elapsed time, process CPU, allocation counts, cumulative requested bytes and peak memory separately. Keep private reports and inputs local.

## Steps

1. Inventory first-party conversions and copies. Replace the scoring point-cloud copy with a borrowed adaptor if split policy, distance expressions and ordered queries remain exact. Test directly and against all frozen hulls.
2. Make mesh data and scratch lifetimes explicit in a separate slice. Prioritize an identified repetitive allocation site. Keep failure and optional-configuration paths.
3. Recheck the performance model on multiple public fixtures. Gather phase attribution and compare clean binaries before calling any work a bottleneck. Explain large work-count changes with little timing effect; do not add isolated gains.
4. Deliver self-contained offline HTML: changes, removals, evidence by checkpoint, bounds on claims, and remaining work.

## Starting evidence

- `19e5a14`: deleted unused cap area, merge reduction and inactive hull dispatch; 12 exact fixtures. No runtime measurement.
- `c246d6f`: simplified sampling inputs; 40 exact sampler and RNG comparisons, 12 exact fixtures. No runtime measurement.
- Older measurements and caveats: `perf-experiments.md`, `allocation-audit.md`, `cold-line-coverage.md`. Avoid carrying old phase proportions forward without retesting.
