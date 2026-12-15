#include "deps.h"

#include <math.h>
#include <stdio.h>

#define CHECK(condition) do { \
    if (!(condition)) { \
        fprintf(stderr, "%s:%d: %s: %s\n", __FILE__, __LINE__, backend, #condition); \
        return 1; \
    } \
} while (0)

typedef deps_status (*hull_builder)(deps_rows, deps_output *, deps_output *);

static int check_mesh(const char *backend, hull_builder build, deps_rows cloud,
                      int vertex_count, int face_count, const double interior[3])
{
    double xyz[17][3] = {{99, 0, 0}};
    int faces[25][3] = {{99, 0, 0}};
    deps_output points = {xyz, 1, 17, NULL, NULL};
    deps_output triangles = {faces, 1, 25, NULL, NULL};
    int edges[16][16] = {{0}};
    const double eps = 1e-6;
    CHECK(build(cloud, &points, &triangles) == DEPS_OK);
    CHECK(points.size == 1u + (size_t)vertex_count);
    CHECK(triangles.size == 1u + (size_t)face_count);
    CHECK(xyz[0][0] == 99 && faces[0][0] == 99);
    for (int f = 1; f <= face_count; ++f) {
        for (int i = 0; i < 3; ++i) {
            int a = faces[f][i], b = faces[f][(i + 1) % 3];
            CHECK(a >= 0 && a < vertex_count && b >= 0 && b < vertex_count && a != b);
            CHECK(++edges[a][b] == 1);
        }
        const double *a = xyz[1 + faces[f][0]], *b = xyz[1 + faces[f][1]], *c = xyz[1 + faces[f][2]];
        const double u[] = {b[0] - a[0], b[1] - a[1], b[2] - a[2]};
        const double v[] = {c[0] - a[0], c[1] - a[1], c[2] - a[2]};
        const double n[] = {u[1]*v[2] - u[2]*v[1], u[2]*v[0] - u[0]*v[2], u[0]*v[1] - u[1]*v[0]};
        CHECK(n[0]*(interior[0]-a[0]) + n[1]*(interior[1]-a[1]) + n[2]*(interior[2]-a[2]) < 0);
        const double area2 = sqrt(n[0]*n[0] + n[1]*n[1] + n[2]*n[2]);
        for (size_t i = 0; i < cloud.count; ++i) {
            const double *p = (const double *)((const unsigned char *)cloud.data + i * cloud.stride);
            CHECK(n[0]*(p[0]-a[0]) + n[1]*(p[1]-a[1]) + n[2]*(p[2]-a[2]) <= eps * area2);
        }
    }
    for (int a = 0; a < vertex_count; ++a)
        for (int b = 0; b < vertex_count; ++b)
            CHECK(edges[a][b] == edges[b][a]);
    return 0;
}

int main(void)
{
    const struct { const char *name; hull_builder build; } backends[] = {
        {"Box3D", deps_box3d_hull}, {"Qhull", deps_qhull_hull}, {"convhull_3d", deps_convhull_hull}
    };
    const double tetra[][4] = {{0, 0, 0, 10}, {1, 0, 0, 20}, {0, 1, 0, 30}, {0, 0, 1, 40}};
    // First four points are coplanar. The final point lies inside the cloud.
    const double cube[][3] = {
        {0, 0, 0}, {1, 0, 0}, {1, 1, 0}, {0, 1, 0},
        {0, 0, 1}, {1, 0, 1}, {1, 1, 1}, {0, 1, 1}, {0.5, 0.5, 0.5}
    };
    const double bad[][3] = {{0, 0, 0}, {1, 0, 0}, {0, 1, 0}, {0, 0, NAN}};
    const double thin[][3] = {{0, 0, 0}, {1, 0, 0}, {0, 1, 0}, {0, 0, 0.001}};
    const double tetra_inside[] = {0.25, 0.25, 0.25}, cube_inside[] = {0.5, 0.5, 0.5};
    const deps_rows tetra_rows = {tetra, 4, sizeof(tetra[0])};
    const deps_rows cube_rows = {cube, 9, sizeof(cube[0])};
    for (size_t i = 0; i < sizeof(backends) / sizeof(backends[0]); ++i) {
        const char *backend = backends[i].name;
        hull_builder build = backends[i].build;
        deps_output empty = {0};
        double point_storage[4][3];
        deps_output points = {point_storage, 0, 4, NULL, NULL};
        CHECK(build((deps_rows){NULL, 0, 0}, &points, &empty) == DEPS_NO_RESULT);
        CHECK(build((deps_rows){bad, 4, sizeof(bad[0])}, &points, &empty) == DEPS_NO_RESULT);
        CHECK(points.size == 0 && empty.size == 0);
        deps_output no_points = {0};
        CHECK(build(tetra_rows, &no_points, &empty) == DEPS_OUT_OF_MEMORY);
        CHECK(build(tetra_rows, &points, &empty) == DEPS_OUT_OF_MEMORY);
        if (check_mesh(backend, build, tetra_rows, 4, 4, tetra_inside)) return 1;
        if (check_mesh(backend, build, cube_rows, 8, 12, cube_inside)) return 1;
    }
    const char *backend = "Box3D and convhull_3d degeneracy";
    deps_output points = {0}, triangles = {0};
    CHECK(deps_box3d_hull((deps_rows){thin, 4, sizeof(thin[0])}, &points, &triangles) == DEPS_NO_RESULT);
    CHECK(deps_convhull_hull((deps_rows){cube, 4, sizeof(cube[0])}, &points, &triangles) == DEPS_NO_RESULT);
    return 0;
}
