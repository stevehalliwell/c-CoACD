const std = @import("std");

const core_sources: []const []const u8 = &.{
    "src/bvh.cpp",
    "src/clip.cpp",
    "src/cost.cpp",
    "src/decimate.cpp",
    "src/deps_cdt.cpp",
    "src/deps_score.cpp",
    "src/deps_quickhull.cpp",
    "src/deps_sobol.cpp",
    "src/extrude.cpp",
    "src/io.cpp",
    "src/merge.cpp",
    "src/merge_score.cpp",
    "src/mesh_validation.cpp",
    "src/mcts.cpp",
    "src/model_obj.cpp",
    "src/preprocess.cpp",
    "src/process.cpp",
    "src/shape.cpp",
};
const cdt_sources: []const []const u8 = &.{ "src/cdt/cdt_cap_arena.c", "src/cdt/cdt_predicates.c" };
const core_c_sources: []const []const u8 = cdt_sources ++ &[_][]const u8{
    "src/deps_quickhull_arena.c",
    "src/deps_local_hull.c",
    "src/score_kd3.c",
    "src/triangle_intersection.c",
};
const public_sources: []const []const u8 = &.{ "public/coacd.cpp", "public/coacd_c.cpp" };
const public_headers = [_][]const u8{ "coacd.h", "coacd_c.h", "coacd_export.h" };

const BuildConfig = struct {
    target: std.Build.ResolvedTarget,
    optimize: std.builtin.Optimize,
    msvc: ?std.zig.LibCInstallation = null,
    openvdb_prefix: ?[]const u8 = null,
    openvdb_libraries: []const []const u8 = &.{},

    fn module(c: BuildConfig, b: *std.Build, cpp: bool) *std.Build.Module {
        const m = b.createModule(.{
            .target = c.target,
            .optimize = c.optimize,
            .link_libcpp = if (c.msvc != null) false else if (cpp) true else null,
            .link_libc = if (c.msvc != null) false else if (cpp) null else true,
        });
        if (c.msvc) |msvc| {
            // Use the supplied MSVC STL and dynamic CRT, not Zig's libc++ or static CRT.
            const sdk_headers = std.fs.path.dirname(msvc.include_dir.?) orelse msvc.include_dir.?;
            for ([_][]const u8{ msvc.sys_include_dir.?, msvc.include_dir.?, b.pathJoin(&.{ sdk_headers, "um" }), b.pathJoin(&.{ sdk_headers, "shared" }) }) |dir|
                m.addSystemIncludePath(.{ .cwd_relative = dir });
            for ([_][]const u8{ msvc.msvc_lib_dir.?, msvc.crt_dir.?, msvc.kernel32_lib_dir.? }) |dir|
                m.addLibraryPath(.{ .cwd_relative = dir });
            for ([_][]const u8{ "_MT", "_DLL", "NOMINMAX", "_USE_MATH_DEFINES" }) |macro|
                m.addCMacro(macro, "1");
            for ([_][]const u8{ "msvcrt", "msvcprt", "vcruntime", "ucrt", "oldnames", "kernel32", "advapi32" }) |lib|
                m.linkSystemLibrary(lib, .{ .use_pkg_config = .no });
        }
        // Zig propagates a static target's library names, not its search paths.
        if (c.openvdb_prefix) |prefix| m.addLibraryPath(.{ .cwd_relative = b.pathJoin(&.{ prefix, "lib" }) });
        return m;
    }

    fn executable(c: BuildConfig, b: *std.Build, name: []const u8, m: *std.Build.Module) *std.Build.Step.Compile {
        const exe = b.addExecutable(.{ .name = name, .root_module = m });
        if (c.msvc != null) {
            exe.subsystem = .console;
            exe.entry = .{ .symbol_name = "mainCRTStartup" };
        }
        return exe;
    }
};

fn requirePackageFile(b: *std.Build, path: []const u8) void {
    const stat = std.Io.Dir.cwd().statFile(b.graph.io, path, .{}) catch |err|
        invalidBuild(b.fmt("Cannot read OpenVDB package file '{s}': {t}", .{ path, err }));
    if (stat.kind != .file) invalidBuild(b.fmt("OpenVDB package path '{s}' must be a file.", .{path}));
}

fn invalidBuild(message: []const u8) noreturn {
    std.log.err("{s}", .{message});
    std.process.exit(1);
}

pub fn build(b: *std.Build) void {
    const target = b.standardTargetOptions(.{});
    const optimize = b.standardOptimizeOption(.{});
    const windows = target.result.os.tag == .windows;
    const msvc = windows and target.result.abi == .msvc;
    const msvc_libc = b.option([]const u8, "msvc-libc", "Zig libc configuration for the matching Windows MSVC toolset and SDK");
    const openvdb_prefix = b.option([]const u8, "openvdb-prefix", "Enable repair with a matched static OpenVDB package (include/ and lib/)");
    const openvdb_libraries = b.option([]const []const u8, "openvdb-library", "Link a package library by basename without .lib; repeat for each library") orelse &.{};
    if ((msvc_libc != null or openvdb_prefix != null) and (!msvc or target.result.cpu.arch != .x86_64))
        invalidBuild("The MSVC/OpenVDB profile requires -Dtarget=x86_64-windows-msvc.");
    if (msvc and (msvc_libc == null or optimize != .fast))
        invalidBuild("The MSVC profile requires -Dmsvc-libc=FILE and -Doptimize=ReleaseFast.");
    if ((openvdb_prefix != null) != (openvdb_libraries.len != 0))
        invalidBuild("Pass -Dopenvdb-prefix and at least one -Dopenvdb-library together.");
    if (openvdb_prefix) |prefix| {
        requirePackageFile(b, b.pathJoin(&.{ prefix, "include", "openvdb", "openvdb.h" }));
        for (openvdb_libraries) |lib| {
            if (lib.len == 0 or std.mem.startsWith(u8, lib, "-") or std.mem.indexOfAny(u8, lib, "\\/:,;") != null or std.ascii.endsWithIgnoreCase(lib, ".lib"))
                invalidBuild("Each -Dopenvdb-library must be one library basename without .lib.");
            requirePackageFile(b, b.pathJoin(&.{ prefix, "lib", b.fmt("{s}.lib", .{lib}) }));
        }
    }
    const config = BuildConfig{
        .target = target,
        .optimize = optimize,
        .msvc = if (msvc_libc) |file| std.zig.LibCInstallation.parse(b.allocator, b.graph.io, file, &target.result) catch |err|
            invalidBuild(b.fmt("Cannot read MSVC libc configuration '{s}': {t}", .{ file, err })) else null,
        .openvdb_prefix = openvdb_prefix,
        .openvdb_libraries = openvdb_libraries,
    };
    const cold_allocations = b.option(bool, "count-cold-new", "Count ordinary new requests in cold benchmark solves") orelse false;
    const phase_timing = b.option(bool, "profile-phases", "Print coarse static solver phase timings for diagnostics") orelse false;
    const phase_payload = phase_timing and cold_allocations;
    const gate_capture = b.option(bool, "profile-score-gates", "Enable serial gate capture via COACD_SCORE_GATE_CAPTURE") orelse false;
    const cdt_capture = b.option(bool, "capture-cdt-caps", "Enable serial CDT cap capture via COACD_CDT_CAP_CAPTURE") orelse false;
    const cdt_oracle_include = b.option([]const u8, "cdt-oracle-include", "External pinned CDT include directory for differential tests only");

    const static = b.addLibrary(.{
        .name = "coacd",
        .root_module = libraryModule(b, config, "COACD_STATIC"),
    });
    if (phase_timing) static.root_module.addCMacro("COACD_PROFILE_PHASES", "1");
    if (phase_payload) static.root_module.addCMacro("COACD_PROFILE_PHASE_PAYLOAD", "1");
    if (gate_capture) {
        static.root_module.addIncludePath(b.path("."));
        static.root_module.addCMacro("COACD_PROFILE_SCORE_GATES", "1");
    }
    if (cdt_capture) {
        static.root_module.addIncludePath(b.path("."));
        static.root_module.addCMacro("COACD_CAPTURE_CDT_CAPS", "1");
    }
    b.installArtifact(static);

    const cli = config.module(b, true);
    cli.addCMacro("COACD_STATIC", "1");
    cli.addCSourceFiles(.{ .files = &.{"main.cpp"}, .flags = &.{"-std=c++20"} });
    cli.linkLibrary(static);
    b.installArtifact(config.executable(b, "main", cli));

    const shared = b.addLibrary(.{
        .name = if (windows) "lib_coacd" else "_coacd",
        .linkage = .dynamic,
        .root_module = libraryModule(b, config, "_coacd_EXPORTS"),
    });
    if (windows) {
        b.getInstallStep().dependOn(&b.addInstallArtifact(shared, .{ .implib_dir = .disabled }).step);
        b.getInstallStep().dependOn(&b.addInstallFileWithDir(shared.getEmittedImplib(), .lib, "_coacd.lib").step);
    } else {
        b.installArtifact(shared);
    }
    for (public_headers) |header| {
        const source = b.path(b.fmt("public/{s}", .{header}));
        b.getInstallStep().dependOn(&b.addInstallHeaderFile(source, b.fmt("CoACD/{s}", .{header})).step);
    }

    b.getInstallStep().dependOn(&b.addInstallFile(b.path("src/score_kd3.license.txt"), "share/licenses/CoACD/score-kd3.txt").step);
    for ([_][]const u8{ "cdt", "cdt_partition", "cdt_predicates" }) |notice| {
        b.getInstallStep().dependOn(&b.addInstallFile(b.path(b.fmt("src/cdt/{s}.license.txt", .{notice})), b.fmt("share/licenses/CoACD/{s}.txt", .{notice})).step);
    }

    const test_step = b.step("test", "Run API, ownership, Sobol sequence, and workspace reuse checks");
    const static_check = addC99Check(b, config, static, "check_coacd_static");
    static_check.root_module.addCMacro("COACD_STATIC", "1");
    test_step.dependOn(&b.addRunArtifact(static_check).step);

    const shared_check = addC99Check(b, config, shared, "check_coacd_shared");
    const shared_run = if (windows) runBesideDll(b, shared_check, shared) else b.addRunArtifact(shared_check);
    test_step.dependOn(&shared_run.step);

    const deps_check = config.module(b, false);
    deps_check.addIncludePath(b.path("src"));
    deps_check.addCSourceFiles(.{ .files = &.{"tests/check_deps_c99.c"}, .flags = &.{ "-std=c99", "-pedantic-errors" } });
    deps_check.linkLibrary(static);
    test_step.dependOn(&b.addRunArtifact(config.executable(b, "check_deps_c99", deps_check)).step);

    for ([_][]const u8{ "check_clip_vertex_table", "check_scratch_arena", "solver_partition" }) |name| {
        const check = config.module(b, false);
        check.addIncludePath(b.path("src"));
        check.addCSourceFiles(.{ .files = &.{b.fmt("tests/{s}.c", .{name})}, .flags = &.{ "-std=c99", "-pedantic-errors" } });
        test_step.dependOn(&b.addRunArtifact(config.executable(b, name, check)).step);
    }

    const hull_test = b.step("test-local-hull", "Check ordered hull output, fixed scratch, and QuickHull decline");
    test_step.dependOn(hull_test);
    for ([_][]const u8{ "check_local_hull", "check_local_hull_fallback" }) |name| {
        const check = config.module(b, true);
        check.addIncludePath(b.path("src"));
        check.addCSourceFiles(.{ .files = &.{b.fmt("tests/{s}.cpp", .{name})}, .flags = &.{"-std=c++20"} });
        check.linkLibrary(static);
        hull_test.dependOn(&b.addRunArtifact(config.executable(b, name, check)).step);
    }

    const arena_check = b.addRunArtifact(addQuickHullArenaProbe(b, config, static, false));
    const arena_test = b.step("test-quickhull-arena", "Compare fixed-arena QuickHull with the ordered float oracle");
    arena_test.dependOn(&arena_check.step);
    test_step.dependOn(arena_test);
    const arena_bench = b.addRunArtifact(addQuickHullArenaProbe(b, config, static, true));
    b.step("bench-quickhull-arena", "Time isolated vendor and fixed-arena QuickHull builds").dependOn(&arena_bench.step);

    const score_test = b.addRunArtifact(addScoreRunner(b, config, static, .test_runner));
    const score_checks = b.step("test-deps-score", "Check ordered neighbors, exact scores, and scratch ownership");
    score_checks.dependOn(&score_test.step);
    const neighbor_module = config.module(b, true);
    neighbor_module.addIncludePath(b.path("."));
    neighbor_module.addCSourceFiles(.{ .files = &.{"tests/check_score_neighbors.c"}, .flags = &.{ "-std=c99", "-pedantic-errors", "-ffp-contract=off" } });
    neighbor_module.addCSourceFiles(.{ .files = &.{"tests/score_neighbors.cpp"}, .flags = &.{"-std=c++20"} });
    neighbor_module.linkLibrary(static);
    const neighbor_exe = config.executable(b, "check_score_neighbors", neighbor_module);
    const neighbor_run = b.addRunArtifact(neighbor_exe);
    score_checks.dependOn(&neighbor_run.step);
    test_step.dependOn(score_checks);
    const score_bench = b.addRunArtifact(addScoreRunner(b, config, static, .benchmark));
    score_bench.addPassthruArgs();
    b.step("bench-deps-score", "Measure score build and query with fresh or reused scratch").dependOn(&score_bench.step);

    const score_memory_run = b.addRunArtifact(addScoreMemory(b, config, static));
    score_checks.dependOn(&score_memory_run.step);
    b.step("bench-deps-score-memory", "Count score allocation requests and live C++ payload, without timing").dependOn(&score_memory_run.step);

    const replay = config.module(b, true);
    replay.addIncludePath(b.path("."));
    replay.addCSourceFiles(.{ .files = &.{"bench/probes/score_gate_replay.cpp"}, .flags = &.{ "-std=c++20", "-ffp-contract=off" } });
    replay.linkLibrary(static);
    const replay_exe = config.executable(b, "score-gate-replay", replay);
    b.step("score-gate-replay", "Build an allocation-free pair gate capture replay tool").dependOn(&b.addInstallArtifact(replay_exe, .{}).step);

    for ([_][]const u8{
        "check_sobol_2d",       "check_quickhull_reuse",       "check_score_scratch", "check_legacy_mesh_release",
        "check_validation_bvh", "check_triangle_intersection", "check_clip_order",    "check_mcts_order",
        "check_finalize_order", "merge_order",                 "decimate_order",      "extrude_order",
        "check_merge_score",    "check_preprocess",
    }) |name| {
        const check = config.module(b, true);
        check.addCMacro("COACD_STATIC", "1");
        check.addIncludePath(b.path("src"));
        check.addCSourceFiles(.{ .files = &.{b.fmt("tests/{s}.cpp", .{name})}, .flags = &.{"-std=c++20"} });
        if (std.mem.eql(u8, name, "check_preprocess") and config.openvdb_prefix != null)
            check.addCMacro("COACD_EXPECT_REPAIR", "1");
        if (std.mem.eql(u8, name, "check_sobol_2d"))
            check.addCSourceFiles(.{ .files = &.{"tests/reference/sobol.cpp"}, .flags = &.{"-std=c++20"} });
        if (std.mem.eql(u8, name, "check_quickhull_reuse"))
            check.addCSourceFiles(.{ .files = &.{"src/quickhull/QuickHull.cpp"}, .flags = &.{"-std=c++20"} });
        check.linkLibrary(static);
        test_step.dependOn(&b.addRunArtifact(config.executable(b, name, check)).step);
    }

    const mesh_bench = addMeshBench(b, config, static, cold_allocations);
    if (phase_payload) mesh_bench.root_module.addCMacro("COACD_PROFILE_PHASE_PAYLOAD", "1");
    const run_bench = b.addRunArtifact(mesh_bench);
    run_bench.addPassthruArgs();
    b.step("bench", "Measure decomposition, exact reuse, and hull fit").dependOn(&run_bench.step);

    b.step("build-bench", "Install the production decomposition benchmark binary").dependOn(&b.addInstallArtifact(mesh_bench, .{}).step);

    const cdt_checks = b.step("test-cdt", "Check the shipped CDT cap and scratch contracts");
    test_step.dependOn(cdt_checks);
    for ([_][]const u8{
        "edge_table", "ring",       "triangle_rows", "flips",     "cavity", "cavity_discovery",
        "cap_seed",   "row_growth", "cap_insert",    "cap_arena",
    }) |name| {
        const check = config.module(b, false);
        check.addIncludePath(b.path("src"));
        check.addIncludePath(b.path("src/cdt"));
        const source = b.fmt("tests/check_cdt_{s}.c", .{name});
        const needs_predicates = std.mem.eql(u8, name, "flips") or std.mem.eql(u8, name, "cavity") or
            std.mem.eql(u8, name, "cavity_discovery") or std.mem.eql(u8, name, "cap_insert");
        const files: []const []const u8 = if (std.mem.eql(u8, name, "cap_arena"))
            &.{ source, cdt_sources[0], cdt_sources[1] }
        else if (needs_predicates)
            &.{ source, cdt_sources[1] }
        else
            &.{source};
        check.addCSourceFiles(.{ .files = files, .flags = &.{ "-std=c99", "-pedantic-errors" } });
        const exe = config.executable(b, b.fmt("check-cdt-{s}", .{name}), check);
        cdt_checks.dependOn(&b.addRunArtifact(exe).step);
    }
    const cdt_adapter = config.module(b, true);
    cdt_adapter.addIncludePath(b.path("src"));
    cdt_adapter.addIncludePath(b.path("src/cdt"));
    cdt_adapter.addCSourceFiles(.{ .files = &.{"tests/check_cdt_solver_adapter.cpp"}, .flags = &.{"-std=c++20"} });
    cdt_adapter.linkLibrary(static);
    const cdt_adapter_check = config.executable(b, "check-cdt-solver-adapter", cdt_adapter);
    cdt_checks.dependOn(&b.addRunArtifact(cdt_adapter_check).step);
    if (cdt_oracle_include) |include| addCdtOracleChecks(b, config, include);
}

fn addCdtOracleChecks(b: *std.Build, config: BuildConfig, include: []const u8) void {
    const checks = b.step("test-cdt-oracle", "Compare local CDT stages with external pinned reference headers");
    for ([_][]const u8{ "partition", "bulk_order", "predicates", "walk", "constraint_fan", "segment", "super_triangle" }) |name| {
        const check = config.module(b, true);
        check.addIncludePath(b.path("src"));
        check.addIncludePath(b.path("src/cdt"));
        check.addIncludePath(.{ .cwd_relative = include });
        if (std.mem.eql(u8, name, "predicates")) check.addCMacro("COACD_CDT_PREDICATE_TEST", "1");
        if (std.mem.eql(u8, name, "predicates") or std.mem.eql(u8, name, "walk") or
            std.mem.eql(u8, name, "constraint_fan") or std.mem.eql(u8, name, "segment"))
            check.addCSourceFiles(.{ .files = &.{cdt_sources[1]}, .flags = &.{ "-std=c99", "-pedantic-errors" } });
        check.addCSourceFiles(.{ .files = &.{b.fmt("tests/reference/cdt/cdt_{s}_c99.c", .{name})}, .flags = &.{ "-std=c99", "-pedantic-errors" } });
        check.addCSourceFiles(.{ .files = &.{b.fmt("tests/reference/cdt/check_cdt_{s}.cpp", .{name})}, .flags = &.{"-std=c++20"} });
        const exe = config.executable(b, b.fmt("check-cdt-oracle-{s}", .{name}), check);
        checks.dependOn(&b.addRunArtifact(exe).step);
    }
}

fn addMeshBench(b: *std.Build, config: BuildConfig, solver: *std.Build.Step.Compile, cold_allocations: bool) *std.Build.Step.Compile {
    const target = config.target;
    const optimize = config.optimize;
    const hash = b.addObject(.{
        .name = "bench-hash",
        .root_module = b.createModule(.{
            .root_source_file = b.path("bench/hash.zig"),
            .target = target,
            .optimize = optimize,
        }),
    });
    const bench = config.module(b, true);
    bench.addObject(hash);
    bench.addCMacro("COACD_STATIC", "1");
    if (cold_allocations) bench.addCMacro("COACD_COUNT_COLD_NEW", "1");
    bench.addCMacro("BENCH_ZIG", b.fmt("\"{s}\"", .{@import("builtin").zig_version_string}));
    bench.addCMacro("BENCH_OPTIMIZE", b.fmt("\"{s}\"", .{@tagName(optimize)}));
    bench.addCMacro("BENCH_CPU", b.fmt("\"{s}\"", .{target.result.cpu.model.name}));
    bench.addIncludePath(b.path("src"));
    bench.addIncludePath(b.path("public"));
    bench.addCSourceFiles(.{
        .files = &.{ "bench/mesh_bench.cpp", "bench/quality.cpp" },
        .flags = &.{ "-std=c++20", "-fno-fast-math", "-ffp-contract=off" },
    });
    bench.linkLibrary(solver);
    return config.executable(b, "coacd-bench", bench);
}

fn addQuickHullArenaProbe(b: *std.Build, config: BuildConfig, solver: *std.Build.Step.Compile, measure: bool) *std.Build.Step.Compile {
    const module = config.module(b, true);
    module.addIncludePath(b.path("src"));
    if (measure) module.addCMacro("COACD_BENCH_QUICKHULL_ARENA", "1");
    module.addCSourceFiles(.{
        .files = &.{ "tests/check_quickhull_arena.cpp", "tests/reference/quickhull_oracle.cpp", "src/quickhull/QuickHull.cpp" },
        .flags = &.{"-std=c++20"},
    });
    module.linkLibrary(solver);
    return config.executable(b, if (measure) "coacd-quickhull-arena-bench" else "check_quickhull_arena", module);
}

const ScoreRunner = enum { test_runner, benchmark };

fn addScoreRunner(b: *std.Build, config: BuildConfig, library: *std.Build.Step.Compile, kind: ScoreRunner) *std.Build.Step.Compile {
    const is_bench = kind == .benchmark;
    const starter = b.path("3rd/c-tool-starter");
    const generator = b.createModule(.{ .target = b.graph.host, .optimize = .fast, .link_libc = true });
    generator.addIncludePath(starter);
    generator.addCSourceFiles(.{ .files = &.{"tests/generate_score_runner.c"}, .flags = &.{"-std=c99"} });
    if (is_bench) generator.addCMacro("COACD_GENERATE_SCORE_BENCH", "1");
    const generate = b.addRunArtifact(b.addExecutable(.{
        .name = if (is_bench) "generate_score_bench" else "generate_score_test",
        .root_module = generator,
    }));
    generate.setCwd(b.path("."));
    generate.addFileInput(b.path(if (is_bench) "bench/score_bench.c" else "tests/check_score_contract.c"));

    const module = config.module(b, false);
    module.addIncludePath(starter);
    module.addIncludePath(b.path("."));
    module.addCSourceFile(.{
        .file = generate.captureStdOut(.{ .basename = "score_runner.c" }),
        .flags = &.{ "-std=c99", "-fno-fast-math", "-ffp-contract=off" },
    });
    module.linkLibrary(library);
    return config.executable(b, if (is_bench) "coacd-deps-score-bench" else "check_score_contract", module);
}

fn addScoreMemory(b: *std.Build, config: BuildConfig, library: *std.Build.Step.Compile) *std.Build.Step.Compile {
    const module = config.module(b, true);
    module.addIncludePath(b.path("."));
    module.addCSourceFiles(.{ .files = &.{"bench/probes/score_new_memory.cpp"}, .flags = &.{ "-std=c++20", "-ffp-contract=off" } });
    module.linkLibrary(library);
    return config.executable(b, "coacd-deps-score-memory", module);
}

fn libraryModule(b: *std.Build, config: BuildConfig, linkage_macro: []const u8) *std.Build.Module {
    const module = config.module(b, true);
    module.strip = config.optimize == .fast or config.optimize == .small;
    module.addCSourceFiles(.{ .files = core_sources, .flags = &.{"-std=c++20"} });
    module.addCSourceFiles(.{ .files = core_c_sources, .flags = &.{ "-std=c99", "-pedantic-errors", "-fvisibility=hidden" } });
    module.addCSourceFiles(.{ .files = public_sources, .flags = &.{ "-std=c++20", b.fmt("-D{s}", .{linkage_macro}) } });
    if (config.openvdb_prefix) |prefix| {
        module.addCMacro("COACD_WITH_OPENVDB", "1");
        // Do not add src/ to the C++ search path: src/process.h shadows the MSVC CRT header.
        module.addSystemIncludePath(.{ .cwd_relative = b.pathJoin(&.{ prefix, "include" }) });
        for (config.openvdb_libraries) |lib| module.linkSystemLibrary(lib, .{ .use_pkg_config = .no });
        module.addCSourceFiles(.{ .files = &.{"src/preprocess_vdb.cpp"}, .flags = &.{
            "-std=c++20", "-fno-fast-math", "-DOPENVDB_STATICLIB", "-DBOOST_ALL_NO_LIB",
        } });
    }
    return module;
}

fn addC99Check(b: *std.Build, config: BuildConfig, library: *std.Build.Step.Compile, name: []const u8) *std.Build.Step.Compile {
    const module = config.module(b, false);
    module.addIncludePath(b.path("public"));
    module.addCSourceFiles(.{ .files = &.{"tests/check_coacd_c.c"}, .flags = &.{ "-std=c99", "-pedantic-errors" } });
    module.linkLibrary(library);
    return config.executable(b, name, module);
}

fn runBesideDll(b: *std.Build, exe: *std.Build.Step.Compile, dll: *std.Build.Step.Compile) *std.Build.Step.Run {
    const files = b.addWriteFiles();
    _ = files.addCopyFile(dll.getEmittedBin(), dll.out_filename);
    const check = files.addCopyFile(exe.getEmittedBin(), exe.out_filename);
    return b.addRunFile(check);
}
