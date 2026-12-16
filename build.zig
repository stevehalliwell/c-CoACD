const std = @import("std");

const core_sources: []const []const u8 = &.{
    "src/bvh.cpp",
    "src/clip.cpp",
    "src/cost.cpp",
    "src/deps_local_hull.cpp",
    "src/deps_score.cpp",
    "src/deps_quickhull.cpp",
    "src/deps_sobol.cpp",
    "src/io.cpp",
    "src/logger.cpp",
    "src/mcts.cpp",
    "src/model_obj.cpp",
    "src/process.cpp",
    "src/shape.cpp",
};
const public_sources: []const []const u8 = &.{ "public/coacd.cpp", "public/coacd_c.cpp" };
const public_headers = [_][]const u8{ "coacd.h", "coacd_c.h", "coacd_export.h" };

pub fn build(b: *std.Build) void {
    const target = b.standardTargetOptions(.{});
    const optimize = b.standardOptimizeOption(.{});
    const windows = target.result.os.tag == .windows;
    const cold_allocations = b.option(bool, "count-cold-new", "Count ordinary new requests in cold benchmark solves") orelse false;
    const phase_timing = b.option(bool, "profile-phases", "Print coarse static solver phase timings for diagnostics") orelse false;
    const gate_capture = b.option(bool, "profile-score-gates", "Enable serial gate capture via COACD_SCORE_GATE_CAPTURE") orelse false;
    const cdt_capture = b.option(bool, "capture-cdt-caps", "Enable serial CDT cap capture via COACD_CDT_CAP_CAPTURE") orelse false;
    const experimental_hulls = b.option(bool, "experimental-hulls", "Build the three experimental hull adapters into the static library and test them") orelse false;

    const static = b.addLibrary(.{
        .name = "coacd",
        .root_module = libraryModule(b, target, optimize, "COACD_STATIC", true),
    });
    if (phase_timing) static.root_module.addCMacro("COACD_PROFILE_PHASES", "1");
    if (gate_capture) {
        static.root_module.addIncludePath(b.path("."));
        static.root_module.addCMacro("COACD_PROFILE_SCORE_GATES", "1");
    }
    if (cdt_capture) {
        static.root_module.addIncludePath(b.path("."));
        static.root_module.addCMacro("COACD_CAPTURE_CDT_CAPS", "1");
    }
    if (experimental_hulls) {
        if (!addExperimentalHulls(b, static.root_module)) return;
        static.root_module.addCMacro("COACD_EXPERIMENTAL_HULLS", "1");
    }
    b.installArtifact(static);

    const cli = b.createModule(.{ .target = target, .optimize = optimize, .link_libcpp = true });
    configureCore(cli);
    cli.addCMacro("COACD_STATIC", "1");
    cli.addCSourceFiles(.{ .files = &.{"main.cpp"}, .flags = &.{"-std=c++20"} });
    cli.linkLibrary(static);
    b.installArtifact(b.addExecutable(.{ .name = "main", .root_module = cli }));

    const shared = b.addLibrary(.{
        .name = if (windows) "lib_coacd" else "_coacd",
        .linkage = .dynamic,
        .root_module = libraryModule(b, target, optimize, "_coacd_EXPORTS", true),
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

    const test_step = b.step("test", "Run API, ownership, Sobol sequence, and workspace reuse checks");
    const static_check = addC99Check(b, target, optimize, static, "check_coacd_static");
    static_check.root_module.addCMacro("COACD_STATIC", "1");
    test_step.dependOn(&b.addRunArtifact(static_check).step);

    const shared_check = addC99Check(b, target, optimize, shared, "check_coacd_shared");
    const shared_run = if (windows) runBesideDll(b, shared_check, shared) else b.addRunArtifact(shared_check);
    test_step.dependOn(&shared_run.step);

    const deps_check = b.createModule(.{ .target = target, .optimize = optimize, .link_libc = true });
    deps_check.addIncludePath(b.path("src"));
    deps_check.addCSourceFiles(.{ .files = &.{"tests/check_deps_c99.c"}, .flags = &.{ "-std=c99", "-pedantic-errors" } });
    deps_check.linkLibrary(static);
    test_step.dependOn(&b.addRunArtifact(b.addExecutable(.{ .name = "check_deps_c99", .root_module = deps_check })).step);

    const hull_test = b.step("test-local-hull", "Check ordered hull output, fixed scratch, and QuickHull decline");
    test_step.dependOn(hull_test);
    for ([_][]const u8{ "check_local_hull", "check_local_hull_fallback" }) |name| {
        const check = b.createModule(.{ .target = target, .optimize = optimize, .link_libcpp = true });
        configureCore(check);
        check.addIncludePath(b.path("src"));
        check.addCSourceFiles(.{ .files = &.{b.fmt("tests/{s}.cpp", .{name})}, .flags = &.{"-std=c++20"} });
        check.linkLibrary(static);
        hull_test.dependOn(&b.addRunArtifact(b.addExecutable(.{ .name = name, .root_module = check })).step);
    }

    const arena_check = b.addRunArtifact(addQuickHullArenaProbe(b, target, optimize, static, false));
    const arena_test = b.step("test-quickhull-arena", "Compare fixed-arena QuickHull with the ordered float oracle");
    arena_test.dependOn(&arena_check.step);
    test_step.dependOn(arena_test);
    const arena_bench = b.addRunArtifact(addQuickHullArenaProbe(b, target, optimize, static, true));
    b.step("bench-quickhull-arena", "Time isolated vendor and fixed-arena QuickHull builds").dependOn(&arena_bench.step);

    const score_test = b.addRunArtifact(addScoreRunner(b, target, optimize, static, .test_runner));
    const score_checks = b.step("test-deps-score", "Check ordered neighbors, exact scores, and scratch ownership");
    score_checks.dependOn(&score_test.step);
    const neighbor_module = b.createModule(.{ .target = target, .optimize = optimize, .link_libcpp = true });
    neighbor_module.addIncludePath(b.path("."));
    neighbor_module.addCSourceFiles(.{ .files = &.{"tests/check_score_neighbors.c"}, .flags = &.{ "-std=c99", "-pedantic-errors", "-ffp-contract=off" } });
    neighbor_module.addCSourceFiles(.{ .files = &.{"tests/score_neighbors.cpp"}, .flags = &.{"-std=c++20"} });
    const neighbor_exe = b.addExecutable(.{ .name = "check_score_neighbors", .root_module = neighbor_module });
    const neighbor_run = b.addRunArtifact(neighbor_exe);
    score_checks.dependOn(&neighbor_run.step);
    test_step.dependOn(score_checks);
    const score_bench = b.addRunArtifact(addScoreRunner(b, target, optimize, static, .benchmark));
    score_bench.addPassthruArgs();
    b.step("bench-deps-score", "Measure score build and query with fresh or reused scratch").dependOn(&score_bench.step);

    const score_memory_run = b.addRunArtifact(addScoreMemory(b, target, optimize, static));
    score_checks.dependOn(&score_memory_run.step);
    b.step("bench-deps-score-memory", "Count score allocation requests and live C++ payload, without timing").dependOn(&score_memory_run.step);

    const replay = b.createModule(.{ .target = target, .optimize = optimize, .link_libcpp = true });
    replay.addIncludePath(b.path("."));
    replay.addCSourceFiles(.{ .files = &.{"bench/probes/score_gate_replay.cpp"}, .flags = &.{ "-std=c++20", "-ffp-contract=off" } });
    replay.linkLibrary(static);
    const replay_exe = b.addExecutable(.{ .name = "score-gate-replay", .root_module = replay });
    b.step("score-gate-replay", "Build an allocation-free pair gate capture replay tool").dependOn(&b.addInstallArtifact(replay_exe, .{}).step);

    if (experimental_hulls) {
        const check = b.createModule(.{ .target = target, .optimize = optimize, .link_libc = true });
        check.addIncludePath(b.path("src"));
        check.addCSourceFiles(.{ .files = &.{"tests/check_experimental_hulls.c"}, .flags = &.{ "-std=c99", "-pedantic-errors" } });
        check.linkLibrary(static);
        const run = b.addRunArtifact(b.addExecutable(.{ .name = "check_experimental_hulls", .root_module = check }));
        b.step("test-hull-backends", "Check experimental hull adapter contracts").dependOn(&run.step);
        test_step.dependOn(&run.step);
    }

    for ([_][]const u8{ "check_sobol_2d", "check_quickhull_reuse", "check_score_scratch", "check_legacy_mesh_release" }) |name| {
        const check = b.createModule(.{ .target = target, .optimize = optimize, .link_libcpp = true });
        configureCore(check);
        check.addCMacro("COACD_STATIC", "1");
        check.addIncludePath(b.path("src"));
        check.addCSourceFiles(.{ .files = &.{b.fmt("tests/{s}.cpp", .{name})}, .flags = &.{"-std=c++20"} });
        if (std.mem.eql(u8, name, "check_sobol_2d"))
            check.addCSourceFiles(.{ .files = &.{"tests/reference/sobol.cpp"}, .flags = &.{"-std=c++20"} });
        if (std.mem.eql(u8, name, "check_quickhull_reuse"))
            check.addCSourceFiles(.{ .files = &.{"src/quickhull/QuickHull.cpp"}, .flags = &.{"-std=c++20"} });
        check.linkLibrary(static);
        test_step.dependOn(&b.addRunArtifact(b.addExecutable(.{ .name = name, .root_module = check })).step);
    }

    const mesh_bench = addMeshBench(b, target, optimize, static, cold_allocations, experimental_hulls, "coacd-bench");
    const run_bench = b.addRunArtifact(mesh_bench);
    run_bench.addPassthruArgs();
    b.step("bench", "Measure decomposition, exact reuse, and hull fit").dependOn(&run_bench.step);

    b.step("build-bench", "Install the production decomposition benchmark binary").dependOn(&b.addInstallArtifact(mesh_bench, .{}).step);

    const cdt_partition = b.createModule(.{ .target = target, .optimize = optimize, .link_libcpp = true });
    cdt_partition.addIncludePath(b.path("src"));
    cdt_partition.addIncludePath(b.path("bench/probes"));
    cdt_partition.addIncludePath(b.path("3rd/cdt/CDT/include"));
    cdt_partition.addCSourceFiles(.{ .files = &.{"tests/cdt_partition_c99.c"}, .flags = &.{ "-std=c99", "-pedantic-errors" } });
    cdt_partition.addCSourceFiles(.{ .files = &.{"tests/check_cdt_partition.cpp"}, .flags = &.{"-std=c++20"} });
    const partition_check = b.addRunArtifact(b.addExecutable(.{ .name = "check-cdt-partition", .root_module = cdt_partition }));
    b.step("test-cdt-partition", "Compare strict-C99 ID partition against pinned CDT").dependOn(&partition_check.step);

    const cdt_bulk_order = b.createModule(.{ .target = target, .optimize = optimize, .link_libcpp = true });
    cdt_bulk_order.addIncludePath(b.path("src"));
    cdt_bulk_order.addIncludePath(b.path("bench/probes"));
    cdt_bulk_order.addIncludePath(b.path("3rd/cdt/CDT/include"));
    cdt_bulk_order.addCSourceFiles(.{ .files = &.{"tests/cdt_bulk_order_c99.c"}, .flags = &.{ "-std=c99", "-pedantic-errors" } });
    cdt_bulk_order.addCSourceFiles(.{ .files = &.{"tests/check_cdt_bulk_order.cpp"}, .flags = &.{"-std=c++20"} });
    const bulk_order_check = b.addRunArtifact(b.addExecutable(.{ .name = "check-cdt-bulk-order", .root_module = cdt_bulk_order }));
    b.step("test-cdt-bulk-order", "Compare strict-C99 bulk insertion order against pinned CDT").dependOn(&bulk_order_check.step);

    const cdt_predicates = b.createModule(.{ .target = target, .optimize = optimize, .link_libcpp = true });
    cdt_predicates.addIncludePath(b.path("bench/probes"));
    cdt_predicates.addIncludePath(b.path("3rd/cdt/CDT/include"));
    cdt_predicates.addCMacro("COACD_CDT_PREDICATE_TEST", "1");
    cdt_predicates.addCSourceFiles(.{ .files = &.{ "bench/probes/cdt_predicates.c", "tests/cdt_predicates_c99.c" }, .flags = &.{ "-std=c99", "-pedantic-errors" } });
    cdt_predicates.addCSourceFiles(.{ .files = &.{"tests/check_cdt_predicates.cpp"}, .flags = &.{"-std=c++20"} });
    const predicate_check = b.addRunArtifact(b.addExecutable(.{ .name = "check-cdt-predicates", .root_module = cdt_predicates }));
    b.step("test-cdt-predicates", "Compare strict-C99 cap predicates against pinned CDT").dependOn(&predicate_check.step);

    const cdt_walk = b.createModule(.{ .target = target, .optimize = optimize, .link_libcpp = true });
    cdt_walk.addIncludePath(b.path("bench/probes"));
    cdt_walk.addIncludePath(b.path("3rd/cdt/CDT/include"));
    cdt_walk.addCSourceFiles(.{ .files = &.{ "bench/probes/cdt_predicates.c", "tests/cdt_walk_c99.c" }, .flags = &.{ "-std=c99", "-pedantic-errors" } });
    cdt_walk.addCSourceFiles(.{ .files = &.{"tests/check_cdt_walk.cpp"}, .flags = &.{"-std=c++20"} });
    const walk_check = b.addRunArtifact(b.addExecutable(.{ .name = "check-cdt-walk", .root_module = cdt_walk }));
    test_step.dependOn(&walk_check.step);
    b.step("test-cdt-walk", "Compare strict-C99 cap walk hits against pinned CDT").dependOn(&walk_check.step);

    const cdt_triangles = b.createModule(.{ .target = target, .optimize = optimize, .link_libc = true });
    cdt_triangles.addIncludePath(b.path("bench/probes"));
    cdt_triangles.addCSourceFiles(.{ .files = &.{"tests/check_cdt_triangle_rows.c"}, .flags = &.{ "-std=c99", "-pedantic-errors" } });
    const triangle_check = b.addRunArtifact(b.addExecutable(.{ .name = "check-cdt-triangle-rows", .root_module = cdt_triangles }));
    test_step.dependOn(&triangle_check.step);
    b.step("test-cdt-triangle-rows", "Check strict-C99 cap triangle writes").dependOn(&triangle_check.step);

    const cdt_flips = b.createModule(.{ .target = target, .optimize = optimize, .link_libc = true });
    cdt_flips.addIncludePath(b.path("bench/probes"));
    cdt_flips.addCSourceFiles(.{ .files = &.{ "tests/check_cdt_flips.c", "bench/probes/cdt_predicates.c" }, .flags = &.{ "-std=c99", "-pedantic-errors" } });
    const flip_check = b.addRunArtifact(b.addExecutable(.{ .name = "check-cdt-flips", .root_module = cdt_flips }));
    test_step.dependOn(&flip_check.step);
    b.step("test-cdt-flips", "Check strict-C99 cap flip decisions and ordering").dependOn(&flip_check.step);

    const cdt_fan = b.createModule(.{ .target = target, .optimize = optimize, .link_libcpp = true });
    cdt_fan.addIncludePath(b.path("bench/probes"));
    cdt_fan.addIncludePath(b.path("3rd/cdt/CDT/include"));
    cdt_fan.addCSourceFiles(.{ .files = &.{ "tests/cdt_constraint_fan_c99.c", "bench/probes/cdt_predicates.c" }, .flags = &.{ "-std=c99", "-pedantic-errors" } });
    cdt_fan.addCSourceFiles(.{ .files = &.{"tests/check_cdt_constraint_fan.cpp"}, .flags = &.{"-std=c++20"} });
    const fan_check = b.addRunArtifact(b.addExecutable(.{ .name = "check-cdt-constraint-fan", .root_module = cdt_fan }));
    test_step.dependOn(&fan_check.step);
    b.step("test-cdt-constraint-fan", "Compare strict-C99 constraint fan decisions against pinned CDT").dependOn(&fan_check.step);

    const cdt_cavity = b.createModule(.{ .target = target, .optimize = optimize, .link_libc = true });
    cdt_cavity.addIncludePath(b.path("bench/probes"));
    cdt_cavity.addIncludePath(b.path("src"));
    cdt_cavity.addCSourceFiles(.{ .files = &.{ "tests/check_cdt_cavity.c", "bench/probes/cdt_predicates.c" }, .flags = &.{ "-std=c99", "-pedantic-errors" } });
    const cavity_check = b.addRunArtifact(b.addExecutable(.{ .name = "check-cdt-cavity", .root_module = cdt_cavity }));
    test_step.dependOn(&cavity_check.step);
    b.step("test-cdt-cavity", "Check strict-C99 cavity filling order and scratch contract").dependOn(&cavity_check.step);

    const cdt_discovery = b.createModule(.{ .target = target, .optimize = optimize, .link_libc = true });
    cdt_discovery.addIncludePath(b.path("bench/probes"));
    cdt_discovery.addIncludePath(b.path("src"));
    cdt_discovery.addCSourceFiles(.{ .files = &.{ "tests/check_cdt_cavity_discovery.c", "bench/probes/cdt_predicates.c" }, .flags = &.{ "-std=c99", "-pedantic-errors" } });
    const discovery_check = b.addRunArtifact(b.addExecutable(.{ .name = "check-cdt-cavity-discovery", .root_module = cdt_discovery }));
    test_step.dependOn(&discovery_check.step);
    b.step("test-cdt-cavity-discovery", "Check strict-C99 cavity discovery order and scratch contract").dependOn(&discovery_check.step);

    const cdt_segment = b.createModule(.{ .target = target, .optimize = optimize, .link_libcpp = true });
    cdt_segment.addIncludePath(b.path("bench/probes"));
    cdt_segment.addIncludePath(b.path("3rd/cdt/CDT/include"));
    cdt_segment.addCSourceFiles(.{ .files = &.{ "tests/cdt_segment_c99.c", "bench/probes/cdt_predicates.c" }, .flags = &.{ "-std=c99", "-pedantic-errors" } });
    cdt_segment.addCSourceFiles(.{ .files = &.{"tests/check_cdt_segment.cpp"}, .flags = &.{"-std=c++20"} });
    const segment_check = b.addRunArtifact(b.addExecutable(.{ .name = "check-cdt-segment", .root_module = cdt_segment }));
    test_step.dependOn(&segment_check.step);
    b.step("test-cdt-segment", "Compare strict-C99 constraint geometry bits against pinned CDT").dependOn(&segment_check.step);

    const cdt_super = b.createModule(.{ .target = target, .optimize = optimize, .link_libcpp = true });
    cdt_super.addIncludePath(b.path("bench/probes"));
    cdt_super.addIncludePath(b.path("src"));
    cdt_super.addIncludePath(b.path("3rd/cdt/CDT/include"));
    cdt_super.addCSourceFiles(.{ .files = &.{"tests/cdt_super_triangle_c99.c"}, .flags = &.{ "-std=c99", "-pedantic-errors" } });
    cdt_super.addCSourceFiles(.{ .files = &.{"tests/check_cdt_super_triangle.cpp"}, .flags = &.{"-std=c++20"} });
    const super_check = b.addRunArtifact(b.addExecutable(.{ .name = "check-cdt-super-triangle", .root_module = cdt_super }));
    test_step.dependOn(&super_check.step);
    b.step("test-cdt-super-triangle", "Compare strict-C99 cap bounds and initial triangle bits against pinned CDT").dependOn(&super_check.step);

    const cdt_seed = b.createModule(.{ .target = target, .optimize = optimize, .link_libc = true });
    cdt_seed.addIncludePath(b.path("bench/probes"));
    cdt_seed.addIncludePath(b.path("src"));
    cdt_seed.addCSourceFiles(.{ .files = &.{"tests/check_cdt_cap_seed.c"}, .flags = &.{ "-std=c99", "-pedantic-errors" } });
    const seed_check = b.addRunArtifact(b.addExecutable(.{ .name = "check-cdt-cap-seed", .root_module = cdt_seed }));
    test_step.dependOn(&seed_check.step);
    b.step("test-cdt-cap-seed", "Check strict-C99 initialization of the reserved cap rows").dependOn(&seed_check.step);

    const cdt_rows = b.createModule(.{ .target = target, .optimize = optimize, .link_libc = true });
    cdt_rows.addIncludePath(b.path("bench/probes"));
    cdt_rows.addIncludePath(b.path("src"));
    cdt_rows.addCSourceFiles(.{ .files = &.{"tests/check_cdt_row_growth.c"}, .flags = &.{ "-std=c99", "-pedantic-errors" } });
    const row_growth_check = b.addRunArtifact(b.addExecutable(.{ .name = "check-cdt-row-growth", .root_module = cdt_rows }));
    test_step.dependOn(&row_growth_check.step);
    b.step("test-cdt-row-growth", "Check strict-C99 cap row growth, shortage and reuse").dependOn(&row_growth_check.step);

    const cdt_insert = b.createModule(.{ .target = target, .optimize = optimize, .link_libc = true });
    cdt_insert.addIncludePath(b.path("bench/probes"));
    cdt_insert.addIncludePath(b.path("src"));
    cdt_insert.addCSourceFiles(.{ .files = &.{ "tests/check_cdt_cap_insert.c", "bench/probes/cdt_predicates.c" }, .flags = &.{ "-std=c99", "-pedantic-errors" } });
    const insert_check = b.addRunArtifact(b.addExecutable(.{ .name = "check-cdt-cap-insert", .root_module = cdt_insert }));
    test_step.dependOn(&insert_check.step);
    b.step("test-cdt-vertex-insertion", "Check strict-C99 vertex insertion, split repair and scratch rewind").dependOn(&insert_check.step);

    const cdt_kernel = b.createModule(.{ .target = target, .optimize = optimize, .link_libc = true });
    cdt_kernel.addIncludePath(b.path("src"));
    cdt_kernel.addCSourceFiles(.{ .files = &.{"bench/probes/cdt_cap_arena.c"}, .flags = &.{ "-std=c99", "-pedantic-errors" } });
    const cdt_object = b.addObject(.{ .name = "cdt-cap-arena", .root_module = cdt_kernel });

    const cdt_contract = b.createModule(.{ .target = target, .optimize = optimize, .link_libc = true });
    cdt_contract.addIncludePath(b.path("src"));
    cdt_contract.addIncludePath(b.path("bench/probes"));
    cdt_contract.addObject(cdt_object);
    cdt_contract.addCSourceFiles(.{ .files = &.{ "tests/check_cdt_cap_arena.c", "bench/probes/cdt_predicates.c" }, .flags = &.{ "-std=c99", "-pedantic-errors" } });
    const cdt_contract_run = b.addRunArtifact(b.addExecutable(.{ .name = "check-cdt-cap-arena", .root_module = cdt_contract }));
    test_step.dependOn(&cdt_contract_run.step);
    b.step("test-cdt-cap-arena", "Check the standalone C99 CDT cap without a C++ linker").dependOn(&cdt_contract_run.step);

    const cdt_bench_step = b.step("build-bench-cdt-arena", "Install the benchmark-only arena CDT solver");
    const cdt_check_step = b.step("test-cdt-arena-solver", "Check the benchmark-only CDT caller and output contract");
    if (phase_timing or gate_capture or cdt_capture or experimental_hulls) {
        const fail = b.addFail("arena CDT benchmark does not support capture, phase, or hull flags");
        cdt_bench_step.dependOn(&fail.step);
        cdt_check_step.dependOn(&fail.step);
    } else {
        const solver = libraryModule(b, target, optimize, "COACD_STATIC", false);
        solver.addIncludePath(b.path("src"));
        solver.addObject(cdt_object);
        solver.addCSourceFiles(.{ .files = &.{"bench/probes/cdt_predicates.c"}, .flags = &.{ "-std=c99", "-pedantic-errors" } });
        solver.addCSourceFiles(.{ .files = &.{"bench/probes/cdt_solver_adapter.cpp"}, .flags = &.{"-std=c++20"} });
        const arena_solver = b.addLibrary(.{ .name = "coacd-cdt-arena-bench-only", .root_module = solver });
        const candidate = addMeshBench(b, target, optimize, arena_solver, cold_allocations, false, "coacd-bench-cdt-arena");
        cdt_bench_step.dependOn(&b.addInstallArtifact(candidate, .{}).step);

        const check = b.createModule(.{ .target = target, .optimize = optimize, .link_libcpp = true });
        check.addIncludePath(b.path("bench/probes"));
        check.addIncludePath(b.path("src"));
        check.addCSourceFiles(.{ .files = &.{"tests/check_cdt_solver_adapter.cpp"}, .flags = &.{"-std=c++20"} });
        check.linkLibrary(arena_solver);
        const run = b.addRunArtifact(b.addExecutable(.{ .name = "check-cdt-arena-solver", .root_module = check }));
        cdt_check_step.dependOn(&run.step);
    }
}

fn addMeshBench(b: *std.Build, target: std.Build.ResolvedTarget, optimize: std.builtin.Optimize, solver: *std.Build.Step.Compile, cold_allocations: bool, experimental_hulls: bool, name: []const u8) *std.Build.Step.Compile {
    const hash = b.addObject(.{
        .name = "bench-hash",
        .root_module = b.createModule(.{
            .root_source_file = b.path("bench/hash.zig"),
            .target = target,
            .optimize = optimize,
        }),
    });
    const bench = b.createModule(.{ .target = target, .optimize = optimize, .link_libcpp = true });
    bench.addObject(hash);
    configureCore(bench);
    bench.addCMacro("COACD_STATIC", "1");
    if (cold_allocations) bench.addCMacro("COACD_COUNT_COLD_NEW", "1");
    if (experimental_hulls) bench.addCMacro("COACD_EXPERIMENTAL_HULLS", "1");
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
    return b.addExecutable(.{ .name = name, .root_module = bench });
}

fn addQuickHullArenaProbe(b: *std.Build, target: std.Build.ResolvedTarget, optimize: std.builtin.Optimize, solver: *std.Build.Step.Compile, measure: bool) *std.Build.Step.Compile {
    const module = b.createModule(.{ .target = target, .optimize = optimize, .link_libcpp = true });
    module.addIncludePath(b.path("src"));
    if (measure) module.addCMacro("COACD_BENCH_QUICKHULL_ARENA", "1");
    module.addCSourceFiles(.{
        .files = &.{ "tests/check_quickhull_arena.cpp", "tests/reference/quickhull_oracle.cpp", "src/quickhull/QuickHull.cpp" },
        .flags = &.{"-std=c++20"},
    });
    module.linkLibrary(solver);
    return b.addExecutable(.{ .name = if (measure) "coacd-quickhull-arena-bench" else "check_quickhull_arena", .root_module = module });
}

const ScoreRunner = enum { test_runner, benchmark };

fn addScoreRunner(b: *std.Build, target: std.Build.ResolvedTarget, optimize: std.builtin.Optimize, library: *std.Build.Step.Compile, kind: ScoreRunner) *std.Build.Step.Compile {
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

    const module = b.createModule(.{ .target = target, .optimize = optimize, .link_libc = true });
    module.addIncludePath(starter);
    module.addIncludePath(b.path("."));
    module.addCSourceFile(.{
        .file = generate.captureStdOut(.{ .basename = "score_runner.c" }),
        .flags = &.{ "-std=c99", "-fno-fast-math", "-ffp-contract=off" },
    });
    module.linkLibrary(library);
    return b.addExecutable(.{
        .name = if (is_bench) "coacd-deps-score-bench" else "check_score_contract",
        .root_module = module,
    });
}

fn addScoreMemory(b: *std.Build, target: std.Build.ResolvedTarget, optimize: std.builtin.Optimize, library: *std.Build.Step.Compile) *std.Build.Step.Compile {
    const module = b.createModule(.{ .target = target, .optimize = optimize, .link_libcpp = true });
    module.addIncludePath(b.path("."));
    module.addCSourceFiles(.{ .files = &.{"bench/probes/score_new_memory.cpp"}, .flags = &.{ "-std=c++20", "-ffp-contract=off" } });
    module.linkLibrary(library);
    return b.addExecutable(.{ .name = "coacd-deps-score-memory", .root_module = module });
}

fn libraryModule(b: *std.Build, target: std.Build.ResolvedTarget, optimize: std.builtin.Optimize, linkage_macro: []const u8, vendor_cdt: bool) *std.Build.Module {
    const module = b.createModule(.{
        .target = target,
        .optimize = optimize,
        .link_libcpp = true,
        .strip = optimize == .fast or optimize == .small,
    });
    configureCore(module);
    module.addCSourceFiles(.{ .files = core_sources, .flags = &.{"-std=c++20"} });
    if (vendor_cdt) {
        module.addIncludePath(b.path("3rd/cdt/CDT/include"));
        module.addCSourceFiles(.{ .files = &.{"src/deps_cdt.cpp"}, .flags = &.{"-std=c++20"} });
    }
    module.addCSourceFiles(.{ .files = &.{"src/deps_quickhull_arena.c"}, .flags = &.{ "-std=c99", "-pedantic-errors", "-fvisibility=hidden" } });
    module.addCSourceFiles(.{ .files = public_sources, .flags = &.{ "-std=c++20", b.fmt("-D{s}", .{linkage_macro}) } });
    return module;
}

fn addExperimentalHulls(b: *std.Build, module: *std.Build.Module) bool {
    const box3d = b.lazyDependency("box3d", .{});
    const qhull = b.lazyDependency("qhull", .{});
    const convhull = b.lazyDependency("convhull_3d", .{});
    if (box3d == null or qhull == null or convhull == null) return false;

    // Zig keeps these upstream archives' top-level directories.
    const box_dir = "box3d-acf14675405ef8071bdbfbf054b4d7ebb5a5bd1a";
    const qhull_dir = "qhull-8.0.2";
    const convhull_dir = "convhull_3d-c41bf921a74cdd3e8dba61700d95c316840c44e5";
    module.addSystemIncludePath(box3d.?.path(box_dir ++ "/include"));
    module.addSystemIncludePath(qhull.?.path(qhull_dir ++ "/src"));
    module.addSystemIncludePath(convhull.?.path(convhull_dir));
    module.addCSourceFiles(.{
        .files = &.{ "src/deps_box3d.cpp", "src/deps_qhull.cpp", "src/deps_convhull.cpp" },
        .flags = &.{ "-std=c++20", "-fno-fast-math", "-ffp-contract=off" },
    });
    module.addCSourceFiles(.{
        .root = box3d.?.path(box_dir ++ "/src"),
        .files = &.{ "hull.c", "core.c", "math_functions.c", "distance.c", "aabb.c", "simd.c" },
        .flags = &.{ "-std=gnu17", "-ffunction-sections", "-fno-fast-math", "-ffp-contract=off" },
    });
    module.addCSourceFiles(.{
        .root = qhull.?.path(qhull_dir ++ "/src/libqhull_r"),
        .files = &.{
            "global_r.c",     "stat_r.c", "geom2_r.c", "poly2_r.c", "merge_r.c",  "libqhull_r.c",
            "geom_r.c",       "poly_r.c", "qset_r.c",  "mem_r.c",   "random_r.c", "usermem_r.c",
            "userprintf_r.c", "io_r.c",   "user_r.c",
        },
        .flags = &.{ "-std=gnu99", "-fno-fast-math", "-ffp-contract=off" },
    });
    module.addCSourceFile(.{
        .file = b.path("src/convhull_3d.c"),
        .flags = &.{ "-std=c11", "-fno-fast-math", "-ffp-contract=off" },
    });
    return true;
}

fn configureCore(module: *std.Build.Module) void {
    module.addCMacro("WITH_3RD_PARTY_LIBS", "0");
    module.addCMacro("DISABLE_SPDLOG", "1");
}

fn addC99Check(b: *std.Build, target: std.Build.ResolvedTarget, optimize: std.builtin.Optimize, library: *std.Build.Step.Compile, name: []const u8) *std.Build.Step.Compile {
    const module = b.createModule(.{ .target = target, .optimize = optimize, .link_libc = true });
    module.addIncludePath(b.path("public"));
    module.addCSourceFiles(.{ .files = &.{"tests/check_coacd_c.c"}, .flags = &.{ "-std=c99", "-pedantic-errors" } });
    module.linkLibrary(library);
    return b.addExecutable(.{ .name = name, .root_module = module });
}

fn runBesideDll(b: *std.Build, exe: *std.Build.Step.Compile, dll: *std.Build.Step.Compile) *std.Build.Step.Run {
    const files = b.addWriteFiles();
    _ = files.addCopyFile(dll.getEmittedBin(), dll.out_filename);
    const check = files.addCopyFile(exe.getEmittedBin(), exe.out_filename);
    return b.addRunFile(check);
}
