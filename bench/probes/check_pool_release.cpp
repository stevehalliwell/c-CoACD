// Link on ELF with -Wl,--wrap=malloc,--wrap=free. Track the pool's own C calls,
// not process-wide private bytes or a libc allocator's retained pages.
#include <cstddef>
#include <cstdio>
#include <cstdlib>
#include <memory_resource>
#include "nanoflann.hpp"

extern "C" void *__real_malloc(std::size_t);
extern "C" void __real_free(void *);
static bool active;
static unsigned allocations, releases;
extern "C" void *__wrap_malloc(std::size_t size)
{
    void *p = __real_malloc(size);
    if (active && p) ++allocations;
    return p;
}
extern "C" void __wrap_free(void *p)
{
    if (active && p) ++releases;
    __real_free(p);
}

int main()
{
    // Requests exceed a default pool block. Exercise reset, reuse and destruction.
    active = true;
    {
        nanoflann::PooledAllocator pool;
        pool.malloc(16384);
        pool.malloc(16384);
        pool.free_all();
        pool.free_all();
        pool.malloc(16384);
    }
    active = false;
    std::printf("owned: %u allocations, %u releases\n", allocations, releases);
    if (allocations != 3 || releases != 3) return 1;

    alignas(std::max_align_t) std::byte storage[65536];
    std::pmr::monotonic_buffer_resource arena(storage, sizeof storage, std::pmr::null_memory_resource());
    allocations = releases = 0;
    active = true;
    {
        nanoflann::PooledAllocator pool;
        pool.borrow_blocks(arena);
        pool.malloc(16384);
        pool.free_all();
        pool.malloc(16384);
    }
    active = false;
    std::printf("borrowed: %u allocations, %u releases\n", allocations, releases);
    return allocations != 0 || releases != 0;
}
