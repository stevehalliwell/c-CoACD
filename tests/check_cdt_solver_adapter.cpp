#include "cdt_cap_arena.h"

#include <array>
#include <cstdio>
#include <limits>
#include <memory>
#include <vector>

#define CHECK(condition) do { if (!(condition)) { \
    std::fprintf(stderr, "CDT solver adapter check failed at line %d\n", __LINE__); return 1; \
} } while (0)

namespace {
using Row = std::array<int, 3>;
constexpr Row guard{-91, -92, -93};
constexpr deps_xy square[]{{0, 0}, {1, 0}, {1, 1}, {0, 1}};

struct Growth {
    std::vector<Row> rows{guard};
    std::array<Row, 2> expected;
    size_t calls = 0;
    bool allow = true;
};

void *grow(void *context, size_t count)
{
    auto &state = *static_cast<Growth *>(context);
    ++state.calls;
    if (!state.allow) return nullptr;
    // Reenter while the outer cap's topology is still borrowed.
    std::array<Row, 2> nested;
    deps_output out{nested.data(), 0, nested.size(), nullptr, nullptr};
    if (deps_cdt_cap(square, std::size(square), nullptr, 0, &out) != DEPS_OK || nested != state.expected) return nullptr;
    try {
        state.rows.resize(count);
        return state.rows.data();
    } catch (...) {
        return nullptr;
    }
}
}

int main()
{
    // Larger than the retained slab. A fixed prepare must run out before the
    // solver adapter succeeds by growing caller scratch outside the kernel.
    std::vector<deps_xy> grid;
    for (int j = 0; j < 64; ++j)
        for (int i = 0; i < 64; ++i) grid.push_back({double(i), double(j)});
    auto arena = std::make_unique_for_overwrite<unsigned char[]>(2u << 20);
    std::array<unsigned, 1024> flips;
    cdt_cap_prepared prepared{arena.get(), 42, 57};
    cdt_cap_usage used{4, 5};
    const deps_xy nonfinite[]{{0, 0}, {1, 0}, {0, std::numeric_limits<double>::infinity()}};
    const deps_edge bad_edge{1, 5};
    CHECK(cdt_arena_prepare(nonfinite, std::size(nonfinite), nullptr, 0, {}, &prepared, &used) == DEPS_ERROR);
    CHECK(cdt_arena_prepare(square, std::size(square), &bad_edge, 1, {}, &prepared, &used) == DEPS_ERROR);
    CHECK(prepared.rows == arena.get() && prepared.triangle_slots == 42 && prepared.output_rows == 57 &&
          used.flip_ids == 4 && used.arena_bytes == 5);
    CHECK(cdt_arena_prepare(grid.data(), grid.size(), nullptr, 0,
          {flips.data(), 256, arena.get(), 256u << 10}, &prepared, &used) == DEPS_OUT_OF_MEMORY);
    CHECK(prepared.rows == arena.get() && prepared.triangle_slots == 42 && prepared.output_rows == 57 &&
          used.flip_ids == 4 && used.arena_bytes == 5);
    CHECK(cdt_arena_prepare(grid.data(), grid.size(), nullptr, 0,
          {flips.data(), flips.size(), arena.get(), 2u << 20}, &prepared, &used) == DEPS_OK);
    CHECK(prepared.output_rows > 0 && used.arena_bytes > (256u << 10));
    std::vector<Row> expected(prepared.output_rows + 1, guard);
    deps_output fixed{expected.data(), 1, expected.size()-1, nullptr, nullptr};
    CHECK(cdt_arena_emit(&prepared, &fixed) == DEPS_OUT_OF_MEMORY && fixed.size == 1 && expected[1] == guard);
    fixed.capacity = expected.size();
    CHECK(cdt_arena_emit(&prepared, &fixed) == DEPS_OK && fixed.size == expected.size() && expected[0] == guard);
    CHECK(cdt_arena_emit(&prepared, &fixed) == DEPS_ERROR);

    Growth state;
    deps_output small{state.expected.data(), 0, state.expected.size(), nullptr, nullptr};
    CHECK(deps_cdt_cap(square, std::size(square), nullptr, 0, &small) == DEPS_OK && small.size == 2);
    deps_output out{state.rows.data(), 1, 1, &state, grow};
    state.allow = false;
    CHECK(deps_cdt_cap(square, std::size(square), nullptr, 0, &out) == DEPS_OUT_OF_MEMORY && state.calls == 1 &&
          out.data == state.rows.data() && out.size == 1 && out.capacity == 1 && state.rows[0] == guard);
    state.allow = true;
    CHECK(deps_cdt_cap(grid.data(), grid.size(), nullptr, 0, &out) == DEPS_OK && state.calls == 2 &&
          out.size == expected.size() && out.capacity == expected.size() && state.rows == expected);
    CHECK(deps_cdt_cap(square, std::size(square), nullptr, 0, &out) == DEPS_OK && state.calls == 3 &&
          state.rows[expected.size()] == state.expected[0] && state.rows[expected.size()+1] == state.expected[1]);
    return 0;
}
