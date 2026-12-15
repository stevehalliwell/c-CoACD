# Serial core pass

Branch `perf/serial-core`, dedicated worktree `D:/Repos/CoACD-serial-core`, base `c246d6f`. Offline HTML report requested. Checkpoint each reviewed slice. Do not merge or publish.

## Contract

- Preserve ordered hull bytes, quality, RNG and traversal. Required interface: a C99 caller can configure CoACD, supply mesh arrays and receive hulls. Existing installed signatures and ABI are not acceptance gates. Keep them when changing them does not help the core. Keep serial default and third-party sources intact.
- Use caller evidence to delete work. Prefer borrowed arrays, plain data and explicit scratch lifetimes to owning conversion types. Reuse storage before adding a custom allocator. Never reset an arena under a live consumer.
- Separate input preparation, the cold solve, warm reuse, output lookup and validation. Compare uninstrumented serial builds in interleaved runs. Track elapsed time, process CPU, allocation counts, cumulative requested bytes and peak memory separately. Keep private reports and inputs local.

## Steps

1. Inventory first-party conversions and copies. Leave the KD point adaptor unchanged: earlier borrowed vector and span variants were exact but slower. No new evidence warrants repeating them. Remove the unrelated dormant distance debug paths and avoid materializing query coordinates already held contiguously.
2. Reuse merge-score geometry buffers with worker lifetime. Transfer accepted meshes into their slots instead of copying. Keep ordered mesh payloads and optional build paths. Bypass the intermediate C++ result vector on the C99 context path if it can consume native hull models directly.
3. Recheck the performance model on multiple public fixtures. Gather phase attribution and compare clean binaries before calling any work a bottleneck. Explain large work-count changes with little timing effect; do not add isolated gains.
4. Deliver self-contained offline HTML: changes, removals, evidence by checkpoint, bounds on claims, and remaining work.

## Starting evidence

- `19e5a14`: deleted unused cap area, merge reduction and inactive hull dispatch; 12 exact fixtures. No runtime measurement.
- `c246d6f`: simplified sampling inputs; 40 exact sampler and RNG comparisons, 12 exact fixtures. No runtime measurement.
- Older measurements and caveats: `perf-experiments.md`, `allocation-audit.md`, `cold-line-coverage.md`. Avoid carrying old phase proportions forward without retesting.

## Progress

- Step 1 (`cc4fed7`): removed unreachable distance debug branches and borrowed XYZ query arrays directly. Kept the KD dataset layout. 12 frozen fixtures exact; fast tests `18/18`. No standalone timing claim.
- Step 2a (`7b08e86`): reuse two mesh buffers per merge-score worker. `MergeMesh` now overwrites a distinct destination and retains capacity. `ComputeAPX` already clears output length. Transfer accepted pair geometry into its owning slots; no mesh scratch aliases results. Pair order, RNG reseeding before scoring and serial matrix compaction are unchanged. Native install `12/12`, Debug and fast tests `18/18` each, all 12 fixtures exact. Retained scratch can increase peak live memory; measure against the prior checkpoint.
- Step 2b: C99 one-shot and context calls consume recovered native hull models. Do not allocate a second C++ descriptor vector or move per-hull vector descriptors before the C99 capacity checks and float writes. Retain the C++ adapter for existing tools; its layout does not constrain C99. Debug and fast tests `18/18` each, install `12/12`.
