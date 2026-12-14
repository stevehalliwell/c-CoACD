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
