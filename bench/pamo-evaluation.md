# PaMO fixture repair evaluation

PaMO can produce meshes that pass CoACD manifold qualification. It does not preserve input geometry or ordered bytes. Keep each accepted derivative under a new ID. Do not include repair time in decomposition measurements.

## Environment and recipe

- Standalone Ubuntu WSL environment. No Python, CUDA, or Docker dependency in the Zig build. RTX 3060 Ti, Python 3.10.22, PyTorch 2.5.1+cu124, CUDA toolkit 12.4, Trimesh 4.4.0.
- Pin [PaMO `a10e343`](https://github.com/SarahWeiii/pamo/tree/a10e34351eb7de71f41eb279e7ab9b2b101cf7a4), [cumesh2sdf `7789ade`](https://github.com/eliphatfs/cumesh2sdf/tree/7789ade81bcd5fa77112d2cb5d825ed0e634e76b), [pdmc `5440631`](https://github.com/seonghunn/pdmc/tree/54406314bb9870c2c1b3c2badfde3f6d01f1e499), and PaMO's Warp submodule `fd17b859`. Build CUDA extensions for compute capability 8.6. Build Warp with `--quick --no_standalone`. Review third-party terms before reuse or redistribution; pdmc package metadata declares CC BY-NC 4.0.
- Load geometry-only OBJ without Trimesh input processing. For the full pipeline, enable remeshing and safe projection and set `ratio=1.0`, `min_verts=0`. Ratio is a face target, not a fidelity setting. For remesh-only, call PaMO's `preprocess_mesh` and `remesh`, set the specified grid resolution with `band=3/R` and `margin=1+2*band`, then restore the translation. Export with Trimesh default OBJ settings.
- Qualify output with `zig build bench --release=fast -- --qualify-only --no-controls --mesh ID FILE.obj`. Check source-to-derivative and derivative-to-source closest surface distances using 4,096 deterministic area-weighted samples per direction. Normalize by source AABB diagonal. Time qualified derivatives in a separate cohort. Require feature probes and an explicit drift budget before claiming equivalence with an original. Pin output bytes; a repeated repair can produce different geometry.

## Public candidates

**Voron A-drive frame.** [Pinned STL](https://github.com/VoronDesign/Voron-2/blob/45128487e8e8e4aa113bb2cbfdf5bf6752d242d3/STLs/Gantry/AB_Drive_Units/a_drive_frame_lower.stl), [GPLv3](https://github.com/VoronDesign/Voron-2/blob/45128487e8e8e4aa113bb2cbfdf5bf6752d242d3/LICENSE). Exact-weld binary STL positions in triangle traversal order. Original STL SHA-256 `83fc8c9857b55a51a7cadb8aec633a16443472a1b49318663ea5663540fd1ecf`; welded OBJ SHA-256 `05802db44abff266c952194fb31a3472b882e342bf6252beae6037d3c7f1f155`. The 35,520-triangle input fails CoACD's self-intersection check.

- `voron-frame-pamo-s123-r1`: full pipeline. First output has 34,060 triangles, passes manifold qualification, and has OBJ SHA-256 `580fddb01a3610191aecab1ce8af37e52f3a16dfe0cd14529df55df2035d0ad7`. Sampled p95 drift is `0.216%` source-to-derivative and `0.181%` in reverse. Without projection the p95 values were `0.397%` and `0.370%`.
- Full-pipeline replay also passed but produced 33,940 triangles and a different hash. Pin the first artifact as the timing input; do not regenerate it as an exact baseline. Feature probes still pending.
- Three native Zig 0.17 `fast` runs: medians `5,449 ms` cold, `5,324 ms` fresh cut cache, `7,231 ms` fill, and `158 ms` warm scored-cut reuse. Ordered hull bytes matched across modes and the subsequent replay batch.

**Menger Sponge 3.** [Pinned GLB](https://github.com/elalish/manifold/blob/b34605c60a00466626e3f547a775a36eb8067eb3/samples/models/mengerSponge3.glb). GLB SHA-256 `9b5aa15417428d22a3231bb59f10fd7e86b0130086e32ad41a1dc23416814c3b`. Export positions and indices in original order. OBJ SHA-256 `1fabc3420f3c859d73c928f0549c06f6322124f9d059c054d64e23d1a6b18db9`. The 21,598-triangle original fails CoACD's self-intersection check. Simplification timed out in the tested runs. Remesh-only at grids 128 and 256 exceeded the benchmark input limit.

- `menger-3-pamo-s1-g64`: 64-grid remesh-only output, 97,152 triangles. Passes manifold qualification. OBJ SHA-256 `852bc8c27cfb30a20c65e49f766dcc66163fd0a206fc23d1ca548cd8ba1d38c3`. Sampled p95 drift is `4.01%` source-to-derivative and `1.05%` in reverse. Use only for local timing. The full timing suite hit a 90-second per-case cap. Three cold-only CoACD runs matched exact hull bytes (8 hulls, 255 vertices). Median `49,836 ms`, range `47,777–59,263 ms`. No cache timings from the incomplete run. Fit and through-hole checks and asset license review pending.
