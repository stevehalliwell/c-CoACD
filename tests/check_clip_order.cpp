#include "clip.h"
#include "clip_storage.h"

#include <bit>
#include <cstdint>
#include <cstdio>
#include <string_view>

static coacd::Model octahedron(int subdivisions)
{
    std::vector<coacd::vec3d> points{{1, 0, 0}, {0, 1, 0}, {-1, 0, 0}, {0, -1, 0}, {0, 0, 1}, {0, 0, -1}};
    std::vector<coacd::vec3i> faces;
    for (int i = 0; i < 4; ++i) {
        const int next = (i + 1) % 4;
        faces.push_back({i, next, 4});
        faces.push_back({next, i, 5});
    }
    while (subdivisions--) {
        std::map<std::pair<int, int>, int> midpoints;
        const auto midpoint = [&](int a, int b) {
            const auto [it, inserted] = midpoints.try_emplace(std::minmax(a, b), static_cast<int>(points.size()));
            if (inserted) {
                coacd::vec3d p;
                for (int axis = 0; axis < 3; ++axis) p[axis] = (points[a][axis] + points[b][axis]) / 2;
                points.push_back(p);
            }
            return it->second;
        };
        std::vector<coacd::vec3i> next;
        for (const auto [a, b, c] : faces) {
            const int ab = midpoint(a, b), bc = midpoint(b, c), ca = midpoint(c, a);
            next.insert(next.end(), {{a, ab, ca}, {ab, b, bc}, {ca, bc, c}, {ab, bc, ca}});
        }
        faces.swap(next);
    }
    coacd::Model mesh;
    mesh.Load(std::move(points), std::move(faces));
    return mesh;
}

static void hash_word(uint64_t &digest, uint64_t value)
{
    digest = (digest ^ value) * UINT64_C(1099511628211);
}

static void hash_real(uint64_t &digest, double value)
{
    hash_word(digest, std::bit_cast<uint64_t>(value));
}

static void hash_mesh(uint64_t &digest, const coacd::Model &mesh)
{
    hash_word(digest, mesh.points.size());
    for (const auto &point : mesh.points)
        for (double x : point) hash_real(digest, x);
    hash_word(digest, mesh.triangles.size());
    for (const auto &face : mesh.triangles)
        for (int i : face) hash_word(digest, static_cast<uint32_t>(i));
    for (double x : mesh.bbox) hash_real(digest, x);
}

static bool check_spill()
{
    using namespace coacd;
    alignas(std::max_align_t) unsigned char backing[16];
    ClipArena arena{{backing, sizeof(backing), 0, 0}};
    ClipRows<uint64_t> rows;
    clip_reserve(arena, rows, 2);
    clip_push(arena, rows, UINT64_C(11));
    clip_push(arena, rows, UINT64_C(22));
    const auto *original = rows.data();
    bool ok = arena.fixed.used == arena.fixed.capacity;
    try { clip_push(arena, rows, UINT64_C(33)); ok = false; }
    catch (const std::bad_alloc &) {}
    ok &= rows.data() == original && rows.size() == 2 && rows[0] == 11 && rows[1] == 22;
    ClipSpill *overflow = nullptr;
    arena.overflow = &overflow;
    arena.grow = allocate_clip_spill;
    clip_push(arena, rows, UINT64_C(33));
    ok &= overflow && rows[0] == 11 && rows[1] == 22 && rows[2] == 33;
    ClipTable<int> table;
    for (uint64_t i = 0; i < 70; ++i) clip_claim(arena, table, i << 32, -1) = static_cast<int>(i);
    for (uint64_t i = 0; i < 70; ++i) {
        const int *value = clip_find(table, i << 32);
        ok &= value && *value == static_cast<int>(i);
    }
    ok &= !clip_find(table, 1);
    try { clip_take<int>(arena, SIZE_MAX); ok = false; }
    catch (const std::bad_alloc &) {}
    release_clip_spills(overflow);
    return ok && !overflow;
}

static bool check_split_constraint(coacd::ClipScratch &scratch)
{
    // Direct Clip fixture: six coplanar constraints include crossing diagonals.
    // CDT adds a point at the crossing. Clip must not emit that point or any
    // cap face that references it, but must keep all original border points.
    const std::vector<coacd::vec3d> border{{0, 0, 0}, {2, 0, 0}, {2, 2, 0}, {0, 2, 0}};
    auto points = border;
    points.push_back({1, 1, 1});
    const std::vector<coacd::vec3i> faces{{0, 1, 4}, {1, 2, 4}, {2, 3, 4}, {3, 0, 4}, {0, 2, 4}, {1, 3, 4}};
    coacd::Model mesh, pos, neg;
    auto input = points;
    // Classified but unreferenced vertices must not appear in either child.
    input.push_back({1, 1, -1});
    input.push_back({1, 1, 2});
    mesh.Load(std::move(input), faces);
    coacd::Plane plane(0, 0, 1, 0);
    points.insert(points.end(), border.begin(), border.end());
    return coacd::Clip(mesh, pos, neg, plane, scratch) && plane.pFlag &&
           pos.points == points && pos.triangles == faces && neg.points == border && neg.triangles.empty();
}

int main(int argc, char **argv)
{
    if (!check_spill()) {
        std::fputs("Clip scratch or flat lookup contract failed\n", stderr);
        return 1;
    }
    coacd::ClipScratch scratch;
    if (!check_split_constraint(scratch)) {
        std::fputs("Clip crossing constraint changed original border or emitted a split point/face\n", stderr);
        return 1;
    }
    unsigned succeeded = 0, failed = 0;
    uint64_t digest = UINT64_C(14695981039346656037);
    for (int depth = 0; depth <= 3; ++depth) {
        const auto mesh = octahedron(depth);
        // On-plane edges and entire faces, first-match vertices, both signs,
        // offsets around Plane::Side's tolerance, and planes outside the mesh.
        for (auto normal : {coacd::vec3d{1, 0, 0}, coacd::vec3d{0, -1, 0}, coacd::vec3d{0, 0, 1},
                            coacd::vec3d{1, 1, 0}, coacd::vec3d{1, -1, 1}, coacd::vec3d{1, 2, 3}}) {
            for (double offset : {0., 0x1p-20, 0x1p-19, -0x1p-20, -0x1p-19, 0.125, -0.5, 1., 4.}) {
                coacd::Model pos, neg;
                coacd::Plane plane(normal[0], normal[1], normal[2], offset);
                const bool result = coacd::Clip(mesh, pos, neg, plane, scratch);
                if (result) ++succeeded; else ++failed;
                hash_word(digest, result);
                hash_mesh(digest, pos);
                hash_mesh(digest, neg);
                for (double x : {plane.a, plane.b, plane.c, plane.d}) hash_real(digest, x);
                hash_word(digest, plane.pFlag);
                for (const auto &p : {plane.p0, plane.p1, plane.p2})
                    for (double x : p) hash_real(digest, x);
            }
        }
    }
    // libc++ digest frozen before replacing the map. Freeze the separate Windows
    // MSVC ABI digest from the same solver with OpenVDB disabled.
#ifdef _MSC_VER
    constexpr uint64_t expected = UINT64_C(0xc2e1841ea8b92918);
#else
    constexpr uint64_t expected = UINT64_C(0x24d55c3ab0b34bb8);
#endif
    const bool exact = succeeded == 216 && failed == 0 && digest == expected;
    if (!exact || (argc == 2 && std::string_view(argv[1]) == "--digest"))
        std::printf("%u %u %016llx\n", succeeded, failed, static_cast<unsigned long long>(digest));
    return exact ? 0 : 1;
}
