# First benchmark results (historical)

See the [serial solver update](serial-solver-update.md#matched-cold-comparison) for the later cold comparison. The timings below are the original cache and hotspot evidence, not the current solver baseline.

Windows 11 x64, Ryzen 5 7600, Zig 0.17.0. Native CPU target `znver4`. See [benchmark guide](README.md) for settings, fixture hashes, probes, and commands.

## Exact cache reuse

Three runs per fixture. Cold, prepared-only, fresh-cache, and warm-cache output matched ordered hull bytes at threshold `0.12`. One additional cold setting inside each advertised output range also matched. All required probes passed.

Median fresh scored-cut call versus warm scored-cut call, excluding the earlier cache fill at `0.08`:

- Teapot body: `4,623 ms` vs `1,312 ms` (`3.52×`); 31 fresh searches vs 31 reused cuts and no new searches.
- Teapot lid: `1,521 ms` vs `335 ms` (`4.55×`); 9 fresh searches vs 9 reused cuts and no new searches.
- Torus: `440 ms` vs `58.8 ms` (`7.48×`); 6 reused cuts, no new searches.
- L-prism: `87.5 ms` vs `27.3 ms` (`3.21×`); 1 reused cut, no new searches.
- Cube has no cuts. Its warm call reuses the root score. Do not generalize its time ratio.

Prepared-only saved little: standalone preparation took `18.3 ms` for the body and `6.0 ms` for the lid. Filling an empty scored-cut cache at `0.08` took `6,345 ms` and `2,344 ms` respectively. Warm speedups apply when that earlier solve already happened; pre-filling is not faster for one request.

## Hot spots

One separately instrumented run per teapot fixture, using scoped timers in a scratch build. Times below are exclusive and diagnostic, not speedup measurements. Both cold hull hashes matched the uninstrumented build.

- Cold teapot body: `Clip` `1,733 ms`, `face_hausdorff_distance` `1,527 ms`, `ComputeAPX` `1,224 ms`.
- Cold lid: `ComputeAPX` `516 ms`, `Clip` `481 ms`, `face_hausdorff_distance` `440 ms`.
- Warm: `face_hausdorff_distance` still used `1,198 ms` on the body and `290 ms` on the lid. Finalization dominated: about `1,302 ms` and `330 ms` in the uninstrumented run.

First candidate: remove per-query allocations for the 10-entry nearest-neighbor buffers in `src/hausdorff.h` without changing candidate order or arithmetic. Test against the exact gate. KD-tree construction, clipping, and convex-hull construction need finer profiling before larger rewrites.

## Zig build variants

- `--release=fast` native: keep as performance baseline.
- `--release=safe` and `--release=small` native: exact on all five fixtures. Cold teapot body was about `6.2 s` and `6.3 s`, respectively, versus `4.6 s` with native `fast`. Three-sample runs on the external fixtures and a final recheck agreed on ordering.
- `--release=fast -Dcpu=baseline`: cube, L-prism, and teapot body remained exact. Torus and lid retained the same probes and budget but had higher measured excess. Both failed the fixed zero-regression equivalent gate. No speedup claimed for either.
- No variant qualified as equivalent-only. No positive tolerances were calibrated. Suzanne and the combined teapot assembly failed manifold qualification and were excluded from timing.
