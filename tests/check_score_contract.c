#include "test.h"
#include "tests/score_fixture.h"

#include <float.h>
#include <math.h>

static uint64_t score_bits(double value)
{
    uint64_t bits;
    memcpy(&bits, &value, sizeof bits);
    return bits;
}

/* Original adapter at b270f7a with Zig's GNU ABI. The MSVC ABI small case
   is frozen separately from the same solver with OpenVDB disabled. */
static const uint64_t score_expected[][3] = {
    {UINT64_C(0x3fb3b29d7d635662), UINT64_C(0x3fec34a7614342f5), UINT64_C(0x3fec34a7614342f5)}, /* sparse */
    {UINT64_C(0x3fc95166fe45ec3f), UINT64_C(0x3fe5929ab551fd1f), UINT64_C(0x3fe5929ab551fd1f)}, /* leaf_boundary */
#ifdef _MSC_VER
    {UINT64_C(0x3fc09eeacab398f3), UINT64_C(0x3fd00e763f3be742), UINT64_C(0x3fd00e763f3be742)}, /* small */
#else
    {UINT64_C(0x3fc09eeacab398f3), UINT64_C(0x3fd00e763f3be744), UINT64_C(0x3fd00e763f3be744)}, /* small */
#endif
    {UINT64_C(0x3fc230667bcb06fe), UINT64_C(0x3fdb7b51ef545cf4), UINT64_C(0x3fdb7b51ef545cf4)}, /* default_resolution */
    {UINT64_C(0x3fc8cd6e74dba861), UINT64_C(0x3fe1bd5db9e377f6), UINT64_C(0x3fe1bd5db9e377f6)}, /* large_asymmetric */
    {UINT64_C(0x402cb811d3f71fa5), UINT64_C(0x40302c711a49e51d), UINT64_C(0x40302c711a49e51d)}, /* separated */
};

static int score_check_case(size_t index, deps_score_workspace *scratch)
{
    static score_fixture a, b;
    const score_case *test = &score_cases[index];
    double result[3] = {0};
    score_make_fixture(&a, test->count_a, 0, 0, 1);
    score_make_fixture(&b, test->count_b, 1, test->x_offset, test->scale);
    const deps_mesh_view ma = score_mesh(&a), mb = score_mesh(&b);
    const deps_sample_view sa = score_samples(&a, test->count_a), sb = score_samples(&b, test->count_b);
    TEST_ASSERT(deps_min_point_distance(ma.points, mb.points, &result[0]) == DEPS_OK);
    TEST_ASSERT(deps_sampled_face_distance(ma, sa, mb, sb, scratch, &result[1]) == DEPS_OK);
    TEST_ASSERT(deps_sampled_face_distance(mb, sb, ma, sa, scratch, &result[2]) == DEPS_OK);
    for (size_t i = 0; i < 3; ++i) {
        if (score_bits(result[i]) != score_expected[index][i]) {
            fprintf(stderr, "%s result %zu changed: %a\n", test->name, i, result[i]);
            return 1;
        }
    }
    return 0;
}

TEST(score_fresh_frozen_cases,
    TEST_ASSERT(sizeof score_expected / sizeof *score_expected == sizeof score_cases / sizeof *score_cases);
    for (size_t i = 0; i < sizeof score_cases / sizeof *score_cases; ++i) {
        TEST_ASSERT(score_check_case(i, NULL) == 0);
    }
)

TEST(score_alternate_sizes_two_workspaces,
    deps_score_workspace *first = NULL, *second = NULL;
    TEST_ASSERT(deps_score_workspace_create(&first) == DEPS_OK);
    const deps_status created = deps_score_workspace_create(&second);
    int failed = created != DEPS_OK;
    if (!failed) {
        const size_t order[] = {0, 4, 1, 3, 5, 2, 0};
        for (size_t i = 0; i < sizeof order / sizeof *order; ++i) {
            failed |= score_check_case(order[i], first);
            failed |= score_check_case(order[sizeof order / sizeof *order - 1 - i], second);
        }
    }
    deps_score_workspace_destroy(second);
    deps_score_workspace_destroy(first);
    TEST_ASSERT(!failed);
)

TEST(score_strided_duplicates_and_empty_inputs,
    const double a[3][4] = {{0, 0, 0, 99}, {1, 0, 0, 99}, {0, 1, 0, 99}};
    const double b[3][4] = {{0, 0, 2, -99}, {1, 0, 2, -99}, {0, 1, 2, -99}};
    const int triangle[4] = {0, 1, 2, -1};
    const deps_mesh_view ma = {{a, 3, sizeof a[0]}, {triangle, 1, sizeof triangle}};
    const deps_mesh_view mb = {{b, 3, sizeof b[0]}, {triangle, 1, sizeof triangle}};
    double target[13][4];
    int target_faces[13] = {0};
    for (size_t i = 0; i < 13; ++i) memcpy(target[i], b[i % 3], sizeof target[i]);
    const int source_faces[3] = {0};
    const deps_sample_view sa = {ma.points, source_faces};
    const deps_sample_view sb = {{target, 13, sizeof target[0]}, target_faces};
    const deps_sample_view empty = {{NULL, 0, 0}, NULL};
    double value = -1;
    TEST_ASSERT(deps_min_point_distance(ma.points, sb.points, &value) == DEPS_OK && value == 2);
    TEST_ASSERT(deps_sampled_face_distance(ma, sa, mb, sb, NULL, &value) == DEPS_OK && value == 2);
    TEST_ASSERT(deps_min_point_distance(empty.points, mb.points, &value) == DEPS_OK && value == DBL_MAX);
    TEST_ASSERT(deps_min_point_distance(ma.points, empty.points, &value) == DEPS_OK && value == sqrt(DBL_MAX));
    TEST_ASSERT(deps_sampled_face_distance(ma, empty, mb, sb, NULL, &value) == DEPS_OK && value == DBL_MAX);
    TEST_ASSERT(deps_sampled_face_distance(ma, sa, mb, empty, NULL, &value) == DEPS_OK && value == DBL_MAX);
)

TEST(score_pair_gate_larger_asymmetric_and_zero,
    static score_fixture a, b;
    score_make_fixture(&a, 257, 0, 0, 1);
    score_make_fixture(&b, 263, 1, 0.1875, 0.9375);
    double closest = DBL_MAX;
    for (size_t i = 0; i < 257; ++i) {
        for (size_t j = 0; j < 263; ++j) {
            double squared = 0;
            for (size_t axis = 0; axis < 3; ++axis) {
                const double delta = a.samples[i][axis] - b.samples[j][axis];
                squared += delta * delta;
            }
            if (squared < closest) closest = squared;
        }
    }
    const deps_rows x = score_samples(&a, 257).points, y = score_samples(&b, 263).points;
    double value = -1;
    TEST_ASSERT(deps_min_point_distance(x, y, &value) == DEPS_OK && value == sqrt(closest));
    TEST_ASSERT(deps_min_point_distance(y, x, &value) == DEPS_OK && value == sqrt(closest));
    memcpy(b.samples[262], a.samples[256], sizeof b.samples[262]);
    TEST_ASSERT(deps_min_point_distance(x, y, &value) == DEPS_OK && value == 0);
)

TEST(score_tied_cutoff_selects_distinct_faces,
    const double a[3][3] = {{-2, 0, -2}, {2, 0, -2}, {0, 0, 4}};
    const double b[5][3] = {{0, 0, 0}, {-2, 2, 0}, {2, 2, 0}, {0, -2, 4}, {0, 2, 4}};
    const int ta[1][3] = {{0, 1, 2}}, tb[2][3] = {{0, 1, 2}, {0, 3, 4}};
    const deps_mesh_view ma = {{a, 3, sizeof a[0]}, {ta, 1, sizeof ta[0]}};
    const deps_mesh_view mb = {{b, 5, sizeof b[0]}, {tb, 2, sizeof tb[0]}};
    const double qa[1][3] = {{0, 0, 1}}, qb[13][3] = {{0}};
    const int fa[1] = {0};
    int fb[13] = {0};
    const deps_sample_view sa = {{qa, 1, sizeof qa[0]}, fa};
    const deps_sample_view sb = {{qb, 13, sizeof qb[0]}, fb};
    /* All 13 distances tie. Exactly three IDs miss the ten-sample cutoff.
       Only face 1 contains the query; assigning it to a missed ID scores 1. */
    const double expected[] = {0, 0, 0, 1, 1, 1, 0, 0, 0, 0, 0, 0, 0};
    size_t changed = 0;
    for (size_t i = 0; i < sizeof expected / sizeof *expected; ++i) {
        double value = -1;
        fb[i] = 1;
        TEST_ASSERT(deps_sampled_face_distance(ma, sa, mb, sb, NULL, &value) == DEPS_OK);
        if (value != expected[i]) {
            fprintf(stderr, "tied row %zu: expected %g, got %g\n", i, expected[i], value);
            ++changed;
        }
        fb[i] = 0;
    }
    TEST_ASSERT(changed == 0);
)
