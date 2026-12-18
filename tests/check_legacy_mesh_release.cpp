#include "../public/coacd.h"
#include <cstdio>
#include <cstdlib>
#include <new>

// Count array ownership in the statically linked legacy export. Fail individual
// packing allocations without changing the allocator used by the solver's vectors.
static std::size_t attempts, live, fail_at;
static void *tracked[64];

static std::size_t find_allocation(const void *p)
{
    std::size_t i = 0;
    while (i < live && tracked[i] != p) ++i;
    return i;
}

void *operator new[](std::size_t n)
{
    if (++attempts == fail_at || live == sizeof tracked / sizeof *tracked) throw std::bad_alloc();
    if (void *p = std::malloc(n ? n : 1)) { tracked[live++] = p; return p; }
    throw std::bad_alloc();
}
void operator delete[](void *p) noexcept
{
    // MSVC may send a CRT allocation that bypassed the test's new[] here.
    const auto i = find_allocation(p);
    if (i < live) tracked[i] = tracked[--live];
    std::free(p);
}
void operator delete[](void *p, std::size_t) noexcept { ::operator delete[](p); }

static CoACD_MeshArray run()
{
    double points[] = {0,0,0, 1,0,0, 0,1,0, 0,0,1};
    int faces[] = {0,2,1, 0,1,3, 0,3,2, 1,2,3};
    return CoACD_run({points,4,faces,4}, 0.1, -1, preprocess_off, 50, 100,
                     2, 1, 1, false, false, false, 256, false, 0.01, apx_ch, 0, false);
}

int main()
{
    CoACD_setLogLevel("off");
    const auto initial = live;
    attempts = 0;
    auto mesh = run();
    if (mesh.meshes_count != 1 || mesh.meshes_ptr[0].vertices_count != 4 ||
        mesh.meshes_ptr[0].triangles_count != 4) return 1;
    if (find_allocation(mesh.meshes_ptr) == live ||
        find_allocation(mesh.meshes_ptr[0].vertices_ptr) == live ||
        find_allocation(mesh.meshes_ptr[0].triangles_ptr) == live) return 1;
    const auto last = attempts;
    CoACD_freeMeshArray(mesh);
    if (last < 3 || live != initial) {
        std::fprintf(stderr, "normal release: %zu outstanding arrays\n", live - initial);
        return 1;
    }
    // Last three new[] calls own the descriptor, vertices and triangles.
    for (fail_at = last - 2; fail_at <= last; ++fail_at) {
        attempts = 0;
        try { CoACD_freeMeshArray(run()); return 1; }
        catch (const std::bad_alloc &) {}
        if (attempts != fail_at || live != initial) return 1;
    }
    CoACD_freeMeshArray({nullptr, 0});
    std::puts("legacy mesh arrays: normal release and three packing failures balanced");
}
