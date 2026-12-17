#include "coacd_c.h"

#include <math.h>
#include <stdio.h>
#include <string.h>

#define CHECK(condition) do { \
    if (!(condition)) { \
        fprintf(stderr, "line %d: %s\n", __LINE__, #condition); \
        return 1; \
    } \
} while (0)

static int same_hulls(const coacd_c_result *a, const coacd_c_result *b) {
    if (a->hull_count != b->hull_count || a->point_count != b->point_count) return 0;
    for (size_t i = 0; i < a->hull_count; ++i) {
        if (a->hulls[i].first_point != b->hulls[i].first_point ||
            a->hulls[i].point_count != b->hulls[i].point_count) return 0;
    }
    return memcmp(a->xyz, b->xyz, 3 * a->point_count * sizeof *a->xyz) == 0;
}

static int check_packed_hulls(void) {
    const float points[] = {
        0, 0, 0,  3, 0, 0,  3, 1, 0,  1, 1, 0,  1, 3, 0,  0, 3, 0,
        0, 0, 1,  3, 0, 1,  3, 1, 1,  1, 1, 1,  1, 3, 1,  0, 3, 1
    };
    const uint32_t triangles[] = {
        0, 2, 1,  0, 3, 2,  0, 4, 3,  0, 5, 4,
        6, 7, 8,  6, 8, 9,  6, 9, 10,  6, 10, 11,
        0, 1, 7,  0, 7, 6,  1, 2, 8,  1, 8, 7,  2, 3, 9,  2, 9, 8,
        3, 4, 10, 3, 10, 9,  4, 5, 11, 4, 11, 10, 5, 0, 6,  5, 6, 11
    };
    const size_t index_count = sizeof triangles / sizeof triangles[0];
    coacd_c_settings settings = coacd_c_defaults();
    settings.preprocess = COACD_C_PREPROCESS_OFF;
    settings.threshold = 0.03;
    settings.cut_axes = COACD_C_CUT_X;
    coacd_c_hull hulls[8];
    float xyz[8 * 32 * 3];
    coacd_c_result out = {.hulls = hulls, .hull_capacity = 8,
                          .xyz = xyz, .point_capacity = 8 * 32};
    const char *issue = coacd_c_generate(&settings, points, 12, triangles, index_count, &out);
    if (issue) fprintf(stderr, "%s\n", issue);
    CHECK(issue == NULL);
    CHECK(out.hull_count >= 2 && out.hull_count <= out.hull_capacity);
    size_t next = 0;
    for (size_t i = 0; i < out.hull_count; ++i) {
        CHECK(hulls[i].first_point == next);
        CHECK(hulls[i].point_count >= 4 && hulls[i].point_count <= 32);
        next += hulls[i].point_count;
    }
    CHECK(next == out.point_count && next <= out.point_capacity);

    coacd_c_config config = coacd_c_config_defaults();
    config.preprocess = settings.preprocess;
    config.search.cut_axes = settings.cut_axes;
    coacd_c_run_params run = coacd_c_run_defaults();
    run.threshold = settings.threshold;
    coacd_c_context *context = NULL;
    {
        float copied_points[sizeof points / sizeof points[0]];
        uint32_t copied_triangles[sizeof triangles / sizeof triangles[0]];
        memcpy(copied_points, points, sizeof points);
        memcpy(copied_triangles, triangles, sizeof triangles);
        CHECK(coacd_c_context_create(&config, copied_points, 12, copied_triangles, index_count, &context) == NULL);
        CHECK(context != NULL);
        memset(copied_points, 0, sizeof copied_points);
        memset(copied_triangles, 0, sizeof copied_triangles);
    }
    coacd_c_context *saved = context;
    CHECK(coacd_c_context_create(&config, points, 12, triangles, index_count - 3, &context) != NULL);
    CHECK(context == saved);

    coacd_c_hull cached_hulls[8] = {{0, 0}};
    float cached_xyz[8 * 32 * 3] = {0};
    coacd_c_result cached = {.hulls = cached_hulls, .hull_capacity = 8,
                             .xyz = cached_xyz, .point_capacity = 8 * 32};
    coacd_c_cache_stats stats = {0};
    CHECK(coacd_c_context_run(context, &run, &cached, &stats) == NULL);
    CHECK(same_hulls(&out, &cached));
    CHECK(stats.searched > 0 && stats.reused == 0);

    settings.threshold = run.threshold = 0.12;
    settings.max_hulls = run.max_hulls = 4;
    settings.max_vertices = run.max_vertices = 16;
    CHECK(coacd_c_generate(&settings, points, 12, triangles, index_count, &out) == NULL);
    CHECK(coacd_c_context_run(context, &run, &cached, &stats) == NULL);
    CHECK(same_hulls(&out, &cached));
    CHECK(stats.reused > 0 && stats.searched == 0);

    run.threshold = settings.threshold * 3 / 1.6;
    run.flags |= COACD_C_RUN_REAL_METRIC;
    CHECK(coacd_c_context_run(context, &run, &cached, &stats) == NULL);
    CHECK(same_hulls(&out, &cached));
    run.threshold = settings.threshold;
    run.flags &= ~COACD_C_RUN_REAL_METRIC;

    unsigned char original_result[sizeof cached], original_stats[sizeof stats];
    unsigned char original_hulls[sizeof cached_hulls], original_xyz[sizeof cached_xyz];
    cached.hull_capacity = 0;
    memcpy(original_result, &cached, sizeof cached);
    memcpy(original_stats, &stats, sizeof stats);
    memcpy(original_hulls, cached_hulls, sizeof cached_hulls);
    memcpy(original_xyz, cached_xyz, sizeof cached_xyz);
    CHECK(coacd_c_context_run(context, &run, &cached, &stats) != NULL);
    CHECK(memcmp(original_result, &cached, sizeof cached) == 0);
    cached.hull_capacity = 8;
    memcpy(original_result, &cached, sizeof cached);
    CHECK(coacd_c_context_run(NULL, &run, &cached, &stats) != NULL);
    coacd_c_run_params invalid = run;
    invalid.flags |= 128;
    CHECK(coacd_c_context_run(context, &invalid, &cached, &stats) != NULL);
    CHECK(memcmp(original_result, &cached, sizeof cached) == 0);
    CHECK(memcmp(original_stats, &stats, sizeof stats) == 0);
    CHECK(memcmp(original_hulls, cached_hulls, sizeof cached_hulls) == 0);
    CHECK(memcmp(original_xyz, cached_xyz, sizeof cached_xyz) == 0);

    coacd_c_context *same_profile = NULL, *new_profile = NULL;
    CHECK(coacd_c_context_clone(context, NULL, &same_profile) == NULL);
    config.search.pca = 1;
    CHECK(coacd_c_context_clone(context, &config.search, &new_profile) != NULL && new_profile == NULL);
    config.search.cut_axes = COACD_C_CUT_AUTO;
    config.search.seed = 11;
    config.search.volume_weight = 0.4;
    config.search.mcts_depth = 2;
    config.search.mcts_nodes = 10;
    config.search.mcts_iterations = 20;
    config.search.sample_resolution = 500;
    CHECK(coacd_c_context_clone(context, &config.search, &new_profile) == NULL);
    coacd_c_context_destroy(context);
    CHECK(coacd_c_context_run(same_profile, &run, &cached, &stats) == NULL);
    CHECK(same_hulls(&out, &cached));
    CHECK(stats.searched > 0 && stats.reused == 0);
    coacd_c_context_destroy(same_profile);

    CHECK(coacd_c_context_create(&config, points, 12, triangles, index_count, &context) == NULL);
    run.flags = COACD_C_RUN_EXTRUDE;
    run.max_hulls = -1;
    CHECK(coacd_c_context_run(context, &run, &out, NULL) == NULL);
    CHECK(coacd_c_context_run(new_profile, &run, &cached, &stats) == NULL);
    CHECK(same_hulls(&out, &cached) && stats.reused == 0);
    coacd_c_context_destroy(new_profile);

    config.search.pca = 0;
    config.search.approximation = COACD_C_APPROX_BOX;
    CHECK(coacd_c_context_clone(context, &config.search, &new_profile) == NULL);
    run.flags = COACD_C_RUN_MERGE;
    run.max_hulls = 1;
    run.threshold = 1;
    CHECK(coacd_c_context_run(new_profile, &run, &cached, NULL) == NULL);
    CHECK(cached.hull_count == 1 && cached.point_count == 8);
    unsigned corners = 0;
    for (size_t i = 0; i < cached.point_count; ++i) {
        const float *p = cached.xyz + 3 * i;
        CHECK((fabsf(p[0]) < 1e-5f || fabsf(p[0] - 3) < 1e-5f) &&
              (fabsf(p[1]) < 1e-5f || fabsf(p[1] - 3) < 1e-5f) &&
              (fabsf(p[2]) < 1e-5f || fabsf(p[2] - 1) < 1e-5f));
        corners |= 1u << ((p[0] > 1.5f) + 2 * (p[1] > 1.5f) + 4 * (p[2] > 0.5f));
    }
    CHECK(corners == 255);
    run.flags |= COACD_C_RUN_DECIMATE;
    for (int target = 4; target <= 8; target += 4) {
        run.max_vertices = target;
        CHECK(coacd_c_context_run(new_profile, &run, &cached, NULL) == NULL);
        CHECK(cached.hull_count == 1 && cached.hulls[0].point_count == 8 && cached.point_count == 8);
    }
    coacd_c_context_destroy(new_profile);
    coacd_c_context_destroy(context);
    coacd_c_context_destroy(NULL);
    return 0;
}

int main(void) {
    const float points[] = {0, 0, 0,  1, 0, 0,  0, 1, 0,  0, 0, 1};
    const uint32_t triangles[] = {0, 2, 1,  0, 1, 3,  0, 3, 2,  1, 2, 3};
    coacd_c_settings settings = coacd_c_defaults();
    settings.preprocess = COACD_C_PREPROCESS_OFF;
    settings.max_hulls = 1;
    settings.max_vertices = 4;
    settings.cut_axes = COACD_C_CUT_X;

    coacd_c_hull hulls[2] = {{0, 0}, {123, 456}};
    float xyz[15] = {0};
    xyz[12] = 7;
    coacd_c_result out = {.hulls = hulls, .hull_capacity = 1,
                          .xyz = xyz, .point_capacity = 4};
    const char *issue = coacd_c_generate(&settings, points, 4, triangles, 12, &out);
    if (issue) fprintf(stderr, "%s\n", issue);
    CHECK(issue == NULL);
    CHECK(out.hull_count == 1 && out.point_count == 4);
    CHECK(hulls[0].first_point == 0 && hulls[0].point_count == 4);
    CHECK(hulls[1].first_point == 123 && hulls[1].point_count == 456 && xyz[12] == 7);
    unsigned seen = 0;
    for (size_t i = 0; i < out.point_count; ++i) {
        size_t j;
        for (j = 0; j < 4; ++j) {
            const float *a = xyz + 3 * i, *b = points + 3 * j;
            if (fabsf(a[0] - b[0]) < 1e-5f && fabsf(a[1] - b[1]) < 1e-5f &&
                fabsf(a[2] - b[2]) < 1e-5f) break;
        }
        CHECK(j < 4 && !(seen & (1u << j)));
        seen |= 1u << j;
    }

    unsigned char original_hulls[sizeof hulls], original_xyz[sizeof xyz], original_out[sizeof out];
    memcpy(original_hulls, hulls, sizeof hulls);
    memcpy(original_xyz, xyz, sizeof xyz);

    float bad_points[12];
    memcpy(bad_points, points, sizeof points);
    bad_points[0] = NAN;
    const uint32_t bad_index[] = {0, 1, 4};
    const uint32_t flat_triangle[] = {0, 0, 1};

    out.hull_capacity = 0;
    memcpy(original_out, &out, sizeof out);
    CHECK(coacd_c_generate(&settings, points, 4, triangles, 12, &out) != NULL);
    CHECK(memcmp(original_out, &out, sizeof out) == 0);
    CHECK(memcmp(original_hulls, hulls, sizeof hulls) == 0 && memcmp(original_xyz, xyz, sizeof xyz) == 0);

    out.hull_capacity = 1;
    out.point_capacity = 3;
    memcpy(original_out, &out, sizeof out);
    CHECK(coacd_c_generate(&settings, points, 4, triangles, 12, &out) != NULL);
    CHECK(memcmp(original_out, &out, sizeof out) == 0);
    CHECK(memcmp(original_hulls, hulls, sizeof hulls) == 0 && memcmp(original_xyz, xyz, sizeof xyz) == 0);

    out.point_capacity = 4;
    memcpy(original_out, &out, sizeof out);
    CHECK(coacd_c_generate(&settings, points, 4, bad_index, 3, &out) != NULL);
    CHECK(coacd_c_generate(&settings, points, 4, flat_triangle, 3, &out) != NULL);
    CHECK(coacd_c_generate(&settings, bad_points, 4, triangles, 12, &out) != NULL);
    CHECK(coacd_c_generate(&settings, points, 4, triangles, 11, &out) != NULL);
    settings.cut_axes = 0;
    CHECK(coacd_c_generate(&settings, points, 4, triangles, 12, &out) != NULL);
    CHECK(memcmp(original_out, &out, sizeof out) == 0);
    CHECK(memcmp(original_hulls, hulls, sizeof hulls) == 0 && memcmp(original_xyz, xyz, sizeof xyz) == 0);
    return check_packed_hulls();
}
