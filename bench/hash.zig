const std = @import("std");

export fn bench_sha256(bytes: [*]const u8, len: usize, out: *[32]u8) void {
    std.crypto.hash.sha2.Sha256.hash(bytes[0..len], out, .{});
}
