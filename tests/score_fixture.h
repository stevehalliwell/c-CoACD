#ifndef COACD_SCORE_FIXTURE_H
#define COACD_SCORE_FIXTURE_H

#include "src/deps.h"
#include <stdint.h>

/* Deterministic convex-like surfaces for the private scoring contract.
   Use binary fractions so fixture construction is independent of libm. */
enum { score_vertices = 34, score_triangles = 64, score_sample_limit = 4096 };

typedef struct score_fixture {
    double points[score_vertices][3];
    int triangles[score_triangles][3];
    double samples[score_sample_limit][3];
    int faces[score_sample_limit];
} score_fixture;

static void score_triangle(score_fixture *fixture, size_t *count, int a, int b, int c)
{
    int *triangle = fixture->triangles[(*count)++];
    triangle[0] = a;
    triangle[1] = b;
    triangle[2] = c;
}

static void score_make_fixture(score_fixture *fixture, unsigned count, unsigned variant,
                               double x_offset, double scale)
{
    static const double octagon[8][2] = {
        {1, 0}, {0.6875, 0.6875}, {0, 1}, {-0.6875, 0.6875},
        {-1, 0}, {-0.6875, -0.6875}, {0, -1}, {0.6875, -0.6875}
    };
    static const double height[4] = {-0.75, -0.25, 0.25, 0.75};
    static const double radius[4] = {0.625, 0.9375, 0.9375, 0.625};
    size_t triangles = 0;
    for (int ring = 0; ring < 4; ++ring) {
        for (int i = 0; i < 8; ++i) {
            const int vertex = 8 * ring + i;
            const double r = radius[ring] * scale;
            double *p = fixture->points[vertex];
            p[0] = x_offset + r * octagon[i][0];
            p[1] = r * octagon[i][1] * (variant ? 0.875 : 1.0);
            p[2] = scale * height[ring] + (variant ? p[1] * 0.0625 : 0.0);
            const int next = 8 * ring + (i + 1) % 8;
            if (ring == 0) score_triangle(fixture, &triangles, 32, next, vertex);
            if (ring != 3) {
                score_triangle(fixture, &triangles, vertex, next, next + 8);
                score_triangle(fixture, &triangles, vertex, next + 8, vertex + 8);
            } else {
                score_triangle(fixture, &triangles, vertex, next, 33);
            }
        }
    }
    for (int pole = 0; pole < 2; ++pole) {
        double *p = fixture->points[32 + pole];
        p[0] = x_offset;
        p[1] = 0;
        p[2] = pole ? scale : -scale;
    }
    for (unsigned i = 0; i < count; ++i) {
        const unsigned face = (i * 29u + 7u * variant) % score_triangles;
        unsigned u = (i * 1597u + 101u * variant) % 1024u;
        unsigned v = (i * 1999u + 323u * variant) % 1024u;
        if (u + v > 1024u) { u = 1024u - u; v = 1024u - v; }
        const int *t = fixture->triangles[face];
        for (int axis = 0; axis < 3; ++axis)
            fixture->samples[i][axis] = (fixture->points[t[0]][axis] * (1024u - u - v)
                                         + fixture->points[t[1]][axis] * u
                                         + fixture->points[t[2]][axis] * v) * 0x1p-10;
        fixture->faces[i] = (int)face;
    }
}

static deps_mesh_view score_mesh(const score_fixture *fixture)
{
    return (deps_mesh_view){
        {fixture->points, score_vertices, sizeof(fixture->points[0])},
        {fixture->triangles, score_triangles, sizeof(fixture->triangles[0])}
    };
}

static deps_sample_view score_samples(const score_fixture *fixture, size_t count)
{
    return (deps_sample_view){{fixture->samples, count, sizeof(fixture->samples[0])}, fixture->faces};
}

typedef struct score_case {
    const char *name;
    unsigned count_a, count_b;
    double x_offset, scale;
} score_case;

static const score_case score_cases[] = {
    {"sparse", 3, 8, 0.1875, 0.875},
    {"leaf_boundary", 10, 11, -0.3125, 1.125},
    {"small", 257, 263, 0.1875, 0.9375},
    {"default_resolution", 2000, 2000, 0.3125, 0.875},
    {"large_asymmetric", 4096, 3073, -0.4375, 1.125},
    {"separated", 41, 37, 16, 0.75},
};

#endif
