// Separate serial diagnostic. Measures requested C++ payload, not allocator
// overhead, direct C malloc, reserved pages, or process peak. Never time this binary.
#include "tests/score_fixture.h"

#include <cstddef>
#include <cstdio>
#include <cstdlib>
#include <limits>
#include <memory>
#include <new>

#include "src/score_kd3.h"

namespace {
struct Allocation {
    void *raw;
    std::size_t tracked_bytes;
};

struct Meter {
    std::size_t live, peak, requests, bytes;
    bool active;
};
Meter meter{};
bool reject_requests;

void *allocate(std::size_t bytes, std::size_t alignment)
{
    if (reject_requests) {
        ++meter.requests;
        throw std::bad_alloc{};
    }
    if (alignment < alignof(Allocation)) alignment = alignof(Allocation);
    const auto payload = bytes ? bytes : 1;
    if (payload > std::numeric_limits<std::size_t>::max() - sizeof(Allocation) - (alignment - 1))
        throw std::bad_alloc();
    const auto total = sizeof(Allocation) + alignment - 1 + payload;
    for (;;) {
        if (void *raw = std::malloc(total)) {
            void *aligned = static_cast<char *>(raw) + sizeof(Allocation);
            auto available = total - sizeof(Allocation);
            if (!std::align(alignment, payload, aligned, available)) std::abort();
            const auto tracked = meter.active ? bytes : 0;
            auto *record = reinterpret_cast<Allocation *>(static_cast<char *>(aligned) - sizeof(Allocation));
            ::new (record) Allocation{raw, tracked};
            if (meter.active) {
                ++meter.requests;
                meter.bytes += bytes;
                meter.live += bytes;
                if (meter.live > meter.peak) meter.peak = meter.live;
            }
            return aligned;
        }
        if (const auto handler = std::get_new_handler()) handler();
        else throw std::bad_alloc();
    }
}

void release(void *p) noexcept
{
    if (!p) return;
    const auto *record = reinterpret_cast<const Allocation *>(static_cast<const char *>(p) - sizeof(Allocation));
    meter.live -= record->tracked_bytes;
    std::free(record->raw);
}

void print_memory(const char *name, std::size_t starting_live, Meter result, std::size_t after_release)
{
    std::printf("%s\t%zu\t%zu\t%zu\t%zu\t%zu\t%zu\n", name, result.requests, result.bytes,
                starting_live, result.peak, result.live, after_release);
}

int check_workload(const char *name, const score_fixture &a, const score_fixture &b,
                   const score_case &test, bool face_score, bool reuse, bool large_gate = false)
{
    const auto ma = score_mesh(&a), mb = score_mesh(&b);
    const auto sa = score_samples(&a, test.count_a), sb = score_samples(&b, test.count_b);
    const auto measure = [&](deps_score_workspace *workspace) {
        double value;
        return face_score ? deps_sampled_face_distance(ma, sa, mb, sb, workspace, &value)
                          : deps_min_point_distance(large_gate ? sa.points : ma.points,
                                                    large_gate ? sb.points : mb.points, &value);
    };
    deps_score_workspace *workspace = nullptr;
    meter = {.active = true};
    if (reuse && (deps_score_workspace_create(&workspace) != DEPS_OK ||
                  measure(workspace) != DEPS_OK || measure(workspace) != DEPS_OK)) {
        deps_score_workspace_destroy(workspace);
        meter.active = false;
        return 1;
    }
    const auto start = meter.live;
    meter.peak = start;
    meter.requests = meter.bytes = 0;
    const auto status = measure(workspace);
    const auto result = meter;
    deps_score_workspace_destroy(workspace);
    meter.active = false;
    print_memory(name, start, result, meter.live);
    return status != DEPS_OK || meter.live != 0;
}

int check_fixed_kd()
{
    using namespace coacd::score_detail;
    alignas(KdNode) unsigned char block[4096];
    KdFrame frames[kd_inline_frames];
    double a[13][4]{}, b[33][4]{};
    for (auto &p : b) p[2] = 2;
    const deps_rows rows_a{a, 13, sizeof(a[0])}, rows_b{b, 33, sizeof(b[0])};
    size_t bytes_a, bytes_b, ignored;
    if (!kd_bytes(13, &bytes_a) || !kd_bytes(33, &bytes_b) || bytes_a + bytes_b >= sizeof(block) ||
        kd_bytes(SIZE_MAX, &ignored)) return 1;
    block[bytes_a + bytes_b] = 0x73;
    KdTree tree_a{}, tree_b{};
    meter = {.active = true};
    reject_requests = true;
    bool ok = kd_build(rows_a, block, bytes_a - 1, frames, kd_inline_frames, &tree_a) == DEPS_OUT_OF_MEMORY && !tree_a.points.data;
    ok &= kd_build(rows_a, block + 1, bytes_a, frames, kd_inline_frames, &tree_a) == DEPS_ERROR && !tree_a.points.data;
    ok &= kd_build(rows_a, nullptr, bytes_a, frames, kd_inline_frames, &tree_a) == DEPS_OUT_OF_MEMORY && !tree_a.points.data;
    ok &= kd_build(rows_a, block, bytes_a, frames, 1, &tree_a) == DEPS_OUT_OF_MEMORY && !tree_a.points.data;
    ok &= kd_build(rows_a, block, bytes_a, frames, kd_inline_frames, &tree_a) == DEPS_OK;
    ok &= kd_build(rows_b, block + bytes_a, bytes_b, frames, kd_inline_frames, &tree_b) == DEPS_OK;
    size_t ids[10];
    double sq[10];
    if (ok) {
        ok &= kd_nearest(&tree_a, b[0], 10, ids, sq, frames) == 10 && sq[0] == 4 && sq[9] == 4;
        ok &= kd_nearest(&tree_b, a[0], 1, ids, sq, frames) == 1 && sq[0] == 4;
        ok &= block[bytes_a + bytes_b] == 0x73;
    }
    ok &= meter.requests == 0;
    reject_requests = false;
    meter.active = false;

    deps_score_workspace *workspace = nullptr;
    if (!ok || deps_score_workspace_create(&workspace) != DEPS_OK) return 1;
    const double v0[3][3] = {{0, 0, 0}, {1, 0, 0}, {0, 1, 0}};
    const double v2[3][3] = {{0, 0, 2}, {1, 0, 2}, {0, 1, 2}};
    const int face[3] = {0, 1, 2};
    const int face_ids[320]{};
    const deps_mesh_view mesh_a{{v0, 3, sizeof(v0[0])}, {face, 1, sizeof(face)}};
    const deps_mesh_view mesh_b{{v2, 3, sizeof(v2[0])}, {face, 1, sizeof(face)}};
    double distance = -7;
    const auto score = [&](deps_rows lhs, deps_rows rhs) {
        return deps_sampled_face_distance(mesh_a, {lhs, face_ids}, mesh_b, {rhs, face_ids}, workspace, &distance);
    };
    ok &= score(rows_a, rows_a) == DEPS_OK;
    distance = -7;
    meter = {};
    reject_requests = true;
    ok &= score(rows_a, rows_b) == DEPS_OUT_OF_MEMORY && distance == -7;
    ok &= meter.requests == 1;
    ok &= score(rows_a, rows_a) == DEPS_OK && meter.requests == 1;
    ok &= deps_min_point_distance(rows_a, rows_b, &distance) == DEPS_OK && distance == 2 && meter.requests == 1;
    reject_requests = false;
    ok &= score(rows_a, rows_b) == DEPS_OK && distance == 2;

    // This spatial split produces more than 256 levels. Grow only the DFS
    // frames after warming enough tree backing; then reuse the grown frames.
    double deep[320][3]{};
    const deps_rows rows_deep{deep, 320, sizeof(deep[0])};
    ok &= score(rows_a, rows_deep) == DEPS_OK;
    for (int i = 0; i < 320; ++i) deep[i][0] = std::ldexp(1.0, 4 * i - 1000);
    alignas(KdNode) unsigned char deep_block[320 * (sizeof(KdNode) + sizeof(uint32_t))];
    KdFrame deep_frames[320];
    KdTree deep_tree{};
    ok &= kd_build(rows_deep, deep_block, sizeof(deep_block), deep_frames, 256, &deep_tree) == DEPS_OUT_OF_MEMORY;
    ok &= kd_build(rows_deep, deep_block, sizeof(deep_block), deep_frames, 320, &deep_tree) == DEPS_OK;
    if (ok) ok &= kd_nearest(&deep_tree, deep[319], 1, ids, sq, deep_frames) == 1 && ids[0] == 319 && sq[0] == 0;
    distance = -7;
    meter = {};
    reject_requests = true;
    ok &= score(rows_a, rows_deep) == DEPS_OUT_OF_MEMORY && distance == -7 && meter.requests == 1;
    reject_requests = false;
    ok &= score(rows_a, rows_deep) == DEPS_OK;
    const auto deep_score = distance;
    meter = {};
    reject_requests = true;
    ok &= score(rows_a, rows_deep) == DEPS_OK && distance == deep_score && meter.requests == 0;
    reject_requests = false;
    deps_score_workspace_destroy(workspace);
    if (ok) std::puts("# kd3: fixed scratch, deep frames, no fallback, and recovery passed");
    else std::fputs("kd3 scratch contract failed\n", stderr);
    return !ok;
}
}

void *operator new(std::size_t size) { return allocate(size, alignof(std::max_align_t)); }
void *operator new[](std::size_t size) { return ::operator new(size); }
void *operator new(std::size_t size, std::align_val_t alignment) { return allocate(size, static_cast<std::size_t>(alignment)); }
void *operator new[](std::size_t size, std::align_val_t alignment) { return ::operator new(size, alignment); }
void operator delete(void *p) noexcept { release(p); }
void operator delete[](void *p) noexcept { release(p); }
void operator delete(void *p, std::size_t) noexcept { release(p); }
void operator delete[](void *p, std::size_t) noexcept { release(p); }
void operator delete(void *p, std::align_val_t) noexcept { release(p); }
void operator delete[](void *p, std::align_val_t) noexcept { release(p); }
void operator delete(void *p, std::size_t, std::align_val_t) noexcept { release(p); }
void operator delete[](void *p, std::size_t, std::align_val_t) noexcept { release(p); }

int main()
{
    if (check_fixed_kd()) return 1;
    static score_fixture a, b;
    std::puts("name\tnew_requests\trequested_bytes\tstart_live_bytes\tpeak_live_bytes\tend_live_bytes\tafter_release_live_bytes");
    const auto &gate = score_cases[2];
    score_make_fixture(&a, gate.count_a, 0, 0, 1);
    score_make_fixture(&b, gate.count_b, 1, gate.x_offset, gate.scale);
    if (check_workload("score_merge_gate_34", a, b, gate, false, false)) return 1;
    if (check_workload("score_merge_gate_257x263", a, b, gate, false, false, true)) return 1;
    const auto &face = score_cases[3];
    score_make_fixture(&a, face.count_a, 0, 0, 1);
    score_make_fixture(&b, face.count_b, 1, face.x_offset, face.scale);
    if (check_workload("score_faces_2000_fresh", a, b, face, true, false)) return 1;
    return check_workload("score_faces_2000_reused", a, b, face, true, true);
}
