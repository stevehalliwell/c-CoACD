const std = @import("std");

const core_sources: []const []const u8 = &.{
    "src/btConvexHull/btAlignedAllocator.cpp",
    "src/btConvexHull/btConvexHullComputer.cpp",
    "src/bvh.cpp",
    "src/clip.cpp",
    "src/cost.cpp",
    "src/deps_bullet.cpp",
    "src/deps_cdt.cpp",
    "src/deps_nanoflann.cpp",
    "src/deps_quickhull.cpp",
    "src/deps_sobol.cpp",
    "src/io.cpp",
    "src/logger.cpp",
    "src/mcts.cpp",
    "src/model_obj.cpp",
    "src/process.cpp",
    "src/quickhull/QuickHull.cpp",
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

    const static = b.addLibrary(.{
        .name = "coacd",
        .root_module = libraryModule(b, target, optimize, "COACD_STATIC"),
    });
    if (phase_timing) static.root_module.addCMacro("COACD_PROFILE_PHASES", "1");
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
        .root_module = libraryModule(b, target, optimize, "_coacd_EXPORTS"),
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

    for ([_][]const u8{ "check_sobol_2d", "check_quickhull_reuse", "check_score_scratch", "check_legacy_mesh_release" }) |name| {
        const check = b.createModule(.{ .target = target, .optimize = optimize, .link_libcpp = true });
        configureCore(check);
        check.addCMacro("COACD_STATIC", "1");
        check.addIncludePath(b.path("src"));
        check.addCSourceFiles(.{ .files = &.{b.fmt("tests/{s}.cpp", .{name})}, .flags = &.{"-std=c++20"} });
        if (std.mem.eql(u8, name, "check_sobol_2d"))
            check.addCSourceFiles(.{ .files = &.{"tests/reference/sobol.cpp"}, .flags = &.{"-std=c++20"} });
        check.linkLibrary(static);
        test_step.dependOn(&b.addRunArtifact(b.addExecutable(.{ .name = name, .root_module = check })).step);
    }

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
    bench.addCMacro("BENCH_ZIG", b.fmt("\"{s}\"", .{@import("builtin").zig_version_string}));
    bench.addCMacro("BENCH_OPTIMIZE", b.fmt("\"{s}\"", .{@tagName(optimize)}));
    bench.addCMacro("BENCH_CPU", b.fmt("\"{s}\"", .{target.result.cpu.model.name}));
    bench.addIncludePath(b.path("src"));
    bench.addIncludePath(b.path("public"));
    bench.addCSourceFiles(.{
        .files = &.{ "bench/mesh_bench.cpp", "bench/quality.cpp" },
        .flags = &.{ "-std=c++20", "-fno-fast-math", "-ffp-contract=off" },
    });
    bench.linkLibrary(static);
    const run_bench = b.addRunArtifact(b.addExecutable(.{ .name = "coacd-bench", .root_module = bench }));
    run_bench.addPassthruArgs();
    b.step("bench", "Measure decomposition, exact reuse, and hull fit").dependOn(&run_bench.step);
}

fn libraryModule(b: *std.Build, target: std.Build.ResolvedTarget, optimize: std.builtin.Optimize, linkage_macro: []const u8) *std.Build.Module {
    const module = b.createModule(.{
        .target = target,
        .optimize = optimize,
        .link_libcpp = true,
        .strip = optimize == .fast or optimize == .small,
    });
    module.addIncludePath(b.path("3rd/cdt/CDT/include"));
    configureCore(module);
    module.addCSourceFiles(.{ .files = core_sources, .flags = &.{"-std=c++20"} });
    module.addCSourceFiles(.{ .files = public_sources, .flags = &.{ "-std=c++20", b.fmt("-D{s}", .{linkage_macro}) } });
    return module;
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
