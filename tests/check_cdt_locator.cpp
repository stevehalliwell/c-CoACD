#include "cdt_locator_probe.h"

#include <cstddef>
#include <cstdio>
#include <vector>

int main()
{
    std::vector<deps_xy> grid, queries;
    for (int y = -8; y <= 8; ++y)
        for (int x = -8; x <= 8; ++x) grid.push_back({double(x), double(y)});
    for (int i = 0; i < 256; ++i) {
        grid.push_back({15.0 + (i % 16)*0x1p-12, -10.0 + (i / 16)*0x1p-12});
        queries.push_back({15.0 + (i % 16 + 0.5)*0x1p-12, -10.0 + (i / 16 + 0.5)*0x1p-12});
    }
    for (int y = -12; y <= 12; ++y)
        for (int x = -12; x <= 12; ++x) queries.push_back({x + 0.5, y + 0.5});

    std::vector<std::max_align_t> scratch(1048576 / sizeof(std::max_align_t));
    std::vector<unsigned> vendor(queries.size()), arena(queries.size());
    for (const size_t initial : {size_t(289), grid.size()}) {
        if (!cdt_vendor_locator_ids(grid.data(), grid.size(), initial, queries.data(), queries.size(), vendor.data(), nullptr, 0) ||
            !cdt_arena_locator_ids(grid.data(), grid.size(), initial, queries.data(), queries.size(), arena.data(),
                                   scratch.data(), scratch.size()*sizeof(scratch[0])) || arena != vendor) {
            std::fprintf(stderr, "CDT locator IDs differed (initial %zu)\n", initial);
            return 1;
        }
    }
    std::printf("CDT locator: %zu ordered nearest IDs exact\n", 2*queries.size());
}
