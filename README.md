# c-CoACD — Approximate Convex Decomposition

c-CoACD turns a triangle mesh into convex hulls for collision detection. Use the C99 interface to integrate it into a C application, or the CLI to decompose an OBJ file.

This fork of [SarahWeiii/CoACD](https://github.com/SarahWeiii/CoACD) supports interactive tuning in Workbench. Reuse mesh preparation and scored cuts while changing run settings. The solver tracks ranges of threshold, hull limit, and vertex limit that preserve identical ordered hull output. Optional cut-axis restrictions control which cut-plane normals the solver considers.

See the upstream [project](https://colin97.github.io/CoACD/), [paper](https://arxiv.org/pdf/2205.02961.pdf), [video](https://www.youtube.com/watch?v=r12O0z0723s), and [Unity package](https://github.com/SarahWeiii/CoACD/tree/unity).

![CoACD decomposition examples](assets/teaser.png)

## Build

From the repository root, use Zig 0.17. The default build needs no Git submodules or third-party geometry libraries:

```sh
zig build --release=fast
zig build test --release=fast
```

On Windows x64, link `zig-out/lib/_coacd.lib` and place `zig-out/bin/lib_coacd.dll` beside the executable. `zig-out/lib/coacd.lib` is the static archive. Headers install to `zig-out/include/CoACD`.

The default build requires closed, non-self-intersecting manifold meshes. Its Windows GNU ABI DLL works with MSVC C callers through `coacd_c.h`, but is not a drop-in replacement for Workbench’s MSVC C++ DLL.

### Optional OpenVDB repair

Repair builds support `x86_64-windows-msvc` with `ReleaseFast` only. Supply prebuilt static OpenVDB and its dependency libraries for x64 Release with the matching MSVC STL and dynamic CRT (`/MD`). Stage the matching source and generated headers under `include/` and the `.lib` files under `lib/` in one package prefix. CoACD does not build, fetch, or bundle the package.

Create `msvc-libc.txt` with absolute paths to your matching MSVC toolset and Windows SDK. Replace the placeholders; leave the unused keys empty. Do not quote values inside the file, even if paths have spaces.

```ini
include_dir=<Windows SDK>/Include/<version>/ucrt
sys_include_dir=<MSVC toolset>/include
crt_dir=<Windows SDK>/Lib/<version>/ucrt/x64
msvc_lib_dir=<MSVC toolset>/lib/x64
kernel32_lib_dir=<Windows SDK>/Lib/<version>/um/x64
cc_dir=
darwin_sdk_dir=
```

Example in a POSIX shell on Windows. Pass one `-Dopenvdb-library` per `.lib`, without the extension. The names shown are from the tested package: OpenVDB 8.2.0, oneTBB 2022.0.0, Boost 1.81.0, and zlib 1.2.11 with MSVC 14.38.

```sh
zig build test install -Dtarget=x86_64-windows-msvc -Doptimize=ReleaseFast \
  -Dmsvc-libc="C:/path/to/msvc-libc.txt" -Dopenvdb-prefix="C:/path/to/package" \
  -Dopenvdb-library=libopenvdb -Dopenvdb-library=tbb12 \
  -Dopenvdb-library=libboost_iostreams-vc143-mt-x64-1_81 \
  -Dopenvdb-library=libboost_random-vc143-mt-x64-1_81 -Dopenvdb-library=zlibstatic \
  --prefix zig-out-repair
```

Workbench: build CoACD with Zig, link the worker against `zig-out-repair/lib/_coacd.lib`, and stage `zig-out-repair/bin/lib_coacd.dll` beside it. Use matching MSVC STL and CRT for C++ consumers. Do not add CoACD as a CMake subproject or link the MSVC archive into a Windows GNU C++ binary. Static consumers also link the package libraries.

If the package uses dependency DLLs, make them available for tests and deploy them with the repair build. Review OpenVDB and transitive licenses and include required notices before redistribution. OpenVDB can use threads during repair; the solver remains serial.

- `auto` checks topology and self-intersections first. On geometric refusal, a repair-enabled build logs the reason, attempts OpenVDB remeshing once, and rechecks the derivative before solving. An already valid mesh skips repair.
- `on` forces remeshing in a repair-enabled build. Other builds refuse it. `off` is strict validation without repair.
- Repair can change surfaces, topology and mesh size. It does not modify caller input. Run repair off latency-sensitive threads; failure does not publish partial hulls. A successful remesh is not a fit or clearance guarantee.

## Performance benchmark

Run `zig build bench --release=fast` for generated controls. The [serial solver comparison](bench/serial-solver-update.md) shows 23–49% lower cold solve wall time across six fixtures on one Windows host, versus the Dec 15 serial checkpoint. Merge scoring now measures samples against triangles and can produce different hulls from the older scorer. Later [Clip timings](bench/serial-solver-update.md#follow-up-clip-comparison) use a separate baseline and settings.

See the [benchmark guide](bench/README.md) for fixtures, cache timings, and quality gates.

## C99 interface

Include `<CoACD/coacd_c.h>`. C callers do not need a C++ header; building the library still requires C++20. The existing `CoACD_run` interface remains separate.

```c
coacd_c_settings settings = coacd_c_defaults();
coacd_c_hull hulls[8];
float hull_xyz[8 * 32 * 3];
coacd_c_result result = {
    .hulls = hulls, .hull_capacity = 8,
    .xyz = hull_xyz, .point_capacity = 8 * 32
};
const char *error = coacd_c_generate(&settings, xyz, point_count,
                                     indices, index_count, &result);
```

Input is a welded, consistently wound triangle mesh: `xyz` holds three floats per point, and `index_count` counts individual `uint32_t` indices, not triangles. Each output hull describes a span in `hull_xyz` starting at `3 * hulls[i].first_point`. Output contains ordered vertex sets, not faces. `NULL` means success; a static error string means neither the result nor its buffers changed. Example capacities match the defaults, not library limits. CoACD still allocates internally; serialize calls and keep them off latency-sensitive threads.

### Reuse preparation and scored cuts from C

Create one context per mesh and search profile. Preprocessing and search knobs (PCA, seed, volume weight, sampling, approximation, MCTS, cut axes) are init settings. Threshold, units, merge, decimation, extrusion, and output targets are run parameters. Mesh paths and output formats stay in the CLI. A repair-enabled context stores the qualified derivative and does not repeat repair on later runs.

```c
coacd_c_config config = coacd_c_config_defaults();
coacd_c_run_params run = coacd_c_run_defaults();
coacd_c_context *context = NULL;
coacd_c_cache_stats stats;
const char *error = coacd_c_context_create(&config, xyz, point_count,
                                           indices, index_count, &context);
if (!error) {
    run.threshold = 0.08;
    error = coacd_c_context_run(context, &run, &result, NULL);
}
if (!error) {
    run.threshold = 0.12;
    error = coacd_c_context_run(context, &run, &result, &stats);
    /* On success, stats.reused counts reused cut decisions. */
}
coacd_c_context_destroy(context);
```

Use `coacd_c_context_clone` to copy prepared geometry instead of loading and qualifying it again. Pass a different search profile, or `NULL` to keep the same profile. Each clone starts with empty scored cuts and can outlive its source. Run repeated thresholds in the same context to reuse its cuts.

Serialize calls. Destroy handles with the library that created them. Input arrays can be released after setup. Output buffers stay caller-owned; no final hulls are cached. Solver targets are not output capacities: disabling merge or decimation, or enabling extrusion, can leave more hulls or vertices. With `COACD_C_APPROX_BOX`, allow eight vertices per box even if `run.max_vertices` is lower. A lower target can change the box bounds, not the number of vertices emitted. `zig build test --release=fast` checks cold, warm, and cloned calls through static and shared C libraries. The `bench` step still times C++ only.

## Native CLI

Use a triangle mesh in OBJ format. Without repair, it must be closed and non-self-intersecting. On Windows, the executable is `main.exe`.

```sh
./zig-out/bin/main -i input.obj -o output.obj
```

The CLI writes both `output.obj` and `output.wrl`. Run `bash run_example.sh` to decompose the two manifold [Thingi10K](https://ten-thousand-models.appspot.com/) examples and write results to `outputs/`. The retained Bottle, Kettle, and KitchenPot examples are from [PartNet-M](https://sapien.ucsd.edu/browse) and need repair.

### CLI parameters

- `-i` / `--input`: input mesh (`.obj`).
- `-o` / `--output`: output path (`.obj` or `.wrl`).
- `-t` / `--threshold`: normalized concavity threshold, default `0.05`. Higher values generally produce fewer hulls.
- `-rm` / `--real-metric`: interpret the threshold in meters for a mesh scaled in meters.
- `-pm` / `--preprocess-mode`: `auto` (default), `off`, or `on`. See [repair behavior](#optional-openvdb-repair).
- `-pr` / `--prep-resolution`: OpenVDB grid scale, 5 through 1000, default `50`. Higher values can increase cost and output mesh size.
- `-ro` / `--remesh-output`: save qualified geometry as an OBJ in normalized solver coordinates.
- `-nm` / `--no-merge`: disable merging hulls.
- `-c` / `--max-convex-hull`: hull cap with merge enabled, default `-1` (no cap). Enforcing a cap can exceed the concavity threshold.
- `-mi` / `--mcts-iteration`, `-md` / `--mcts-depth`, `-mn` / `--mcts-node`: search iterations, depth, and child nodes. Increase them to spend more time searching for cuts.
- `-r` / `--resolution`: Hausdorff sampling resolution, default `2000`.
- `--pca`: enable PCA preprocessing.
- `-k`: weight for the volume component of the concavity measure, default `0.3`.
- `-d` / `--decimate`: enable vertex decimation.
- `-dt` / `--max-ch-vertex`: per-hull decimation target, default `256`. In `box` mode, a target below eight can change the box bounds, but each nonempty box still has eight vertex rows.
- `-ex` / `--extrude`: extrude adjacent hulls along overlapping faces.
- `-em` / `--extrude-margin`: normalized extrusion margin, default `0.01`.
- `-am` / `--approximate-mode`: `ch` (convex hulls, default) or `box`.
- `--seed`: set the search seed to repeat a run.
- `-sp` / `--split`: also write each hull to its own file in an `<output>_parts` folder. Use separate files for engines that convexify each input mesh as a whole.

## Citation

```bibtex
@article{wei2022coacd,
  title={Approximate convex decomposition for 3d meshes with collision-aware concavity and tree search},
  author={Wei, Xinyue and Liu, Minghua and Ling, Zhan and Su, Hao},
  journal={ACM Transactions on Graphics (TOG)},
  volume={41},
  number={4},
  pages={1--18},
  year={2022},
  publisher={ACM New York, NY, USA}
}
```
