#include "cdt_cap_arena.h"
#include "cdt_workspace.h"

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
constexpr deps_xy triangle[]{{0, 0}, {2, 0}, {0, 2}};

struct Growth {
    std::vector<Row> rows{guard};
    deps_cdt_workspace *workspace = nullptr;
    Row nested_expected{};
    size_t calls = 0;
    bool allow = true;
};

void *grow(void *context, size_t count)
{
    auto &state = *static_cast<Growth *>(context);
    ++state.calls;
    if (!state.allow) return nullptr;
    // A different cap must not overwrite the outer topology in the shared workspace.
    Row nested = guard;
    deps_output out{nested.data(), 0, 1, nullptr, nullptr};
    if (!state.workspace->busy ||
        deps_cdt_cap_with_workspace(triangle, std::size(triangle), nullptr, 0, state.workspace, &out) != DEPS_OK ||
        !state.workspace->busy || out.size != 1 || nested != state.nested_expected) return nullptr;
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
    std::array<Row, 2> square_expected{};
    deps_output small{square_expected.data(), 0, square_expected.size(), nullptr, nullptr};
    CHECK(deps_cdt_cap(square, std::size(square), nullptr, 0, &small) == DEPS_OK && small.size == 2);
    deps_output nested{state.nested_expected.data(), 0, 1, nullptr, nullptr};
    CHECK(deps_cdt_cap(triangle, std::size(triangle), nullptr, 0, &nested) == DEPS_OK && nested.size == 1);
    {
        deps_cdt_workspace workspace{};
        state.workspace = &workspace;
        deps_output out{state.rows.data(), 1, 1, &state, grow};
        const auto cap = [&](const deps_xy *xy, size_t count) {
            return deps_cdt_cap_with_workspace(xy, count, nullptr, 0, &workspace, &out);
        };
        CHECK(cap(nullptr, 0) == DEPS_NO_RESULT && !workspace.retained && !workspace.busy);
        state.allow = false;
        CHECK(cap(square, std::size(square)) == DEPS_OUT_OF_MEMORY && state.calls == 1 &&
              out.data == state.rows.data() && out.size == 1 && out.capacity == 1 && state.rows[0] == guard);
        const auto *retained = workspace.retained.get();
        CHECK(retained && !workspace.busy);
        {
            deps_cdt_workspace other{};
            Row row = guard;
            deps_output output{row.data(), 0, 1, nullptr, nullptr};
            CHECK(deps_cdt_cap_with_workspace(triangle, std::size(triangle), nullptr, 0, &other, &output) == DEPS_OK &&
                  output.size == 1 && row == state.nested_expected && other.retained && other.retained.get() != retained);
        }
        state.allow = true;
        // Grow while the outer square still occupies the retained slab, not a spill.
        CHECK(cap(square, std::size(square)) == DEPS_OK && state.calls == 2 && out.size == 3 &&
              state.rows[0] == guard && state.rows[1] == square_expected[0] && state.rows[2] == square_expected[1] &&
              workspace.retained.get() == retained && !workspace.busy);
        out.size = 1;
        CHECK(cap(grid.data(), grid.size()) == DEPS_OK && state.calls == 3 && out.size == expected.size() &&
              out.capacity == expected.size() && state.rows == expected && workspace.retained.get() == retained && !workspace.busy);
        out.size = 1;
        CHECK(cap(square, std::size(square)) == DEPS_OK && state.calls == 3 && out.size == 3 &&
              workspace.retained.get() == retained && !workspace.busy);
    }
    // Scratch release cannot invalidate caller output.
    CHECK(state.rows[0] == guard && state.rows[1] == square_expected[0] && state.rows[2] == square_expected[1]);
    return 0;
}
