#include "deps.h"

#include <float.h>
#include <math.h>
#include <stdio.h>

#define CHECK(test) do { if (!(test)) { fprintf(stderr, "deps C99 check failed at line %d\n", __LINE__); return 1; } } while (0)

static void *grow_triangles(void *context, size_t capacity)
{
    return capacity <= 16 ? context : NULL;
}

static int valid_triangles(const int (*triangles)[3], size_t count, int first, int last)
{
    size_t i;
    int j;
    for (i = 0; i < count; ++i)
        for (j = 0; j < 3; ++j)
            if (triangles[i][j] < first || triangles[i][j] > last) return 0;
    return 1;
}

int main(void)
{
    /* Keep C-owned output, including across growth. */
    const deps_xy xy[] = {{0, 0}, {1, 0}, {1, 1}, {0, 1}};
    const deps_edge edges[] = {{1, 2}, {2, 3}, {3, 4}, {4, 1}};
    int triangles[16][3];
    deps_output cap = {triangles, 0, 0, triangles, grow_triangles};
    deps_output no_space = {NULL, 0, 0, NULL, NULL};
    const deps_rows empty = {NULL, 0, 0};
    CHECK(deps_cdt_cap(xy, 4, edges, 4, &cap) == DEPS_OK);
    CHECK(cap.size == 2 && valid_triangles((const int (*)[3])triangles, 2, 1, 4));
    CHECK(deps_cdt_cap(xy, 4, edges, 4, &no_space) == DEPS_OUT_OF_MEMORY);
    CHECK(deps_cdt_cap(NULL, 0, NULL, 0, &no_space) == DEPS_NO_RESULT);

    {
        int seed = -1;
        float point[2];
        CHECK(deps_sobol_next(&seed, point) == DEPS_OK && seed == 1 && point[0] == 0 && point[1] == 0);
        CHECK(deps_sobol_next(&seed, point) == DEPS_OK && seed == 2 && point[0] == 0.5f && point[1] == 0.5f);
        seed = 1 << 29;
        CHECK(deps_sobol_next(&seed, point) == DEPS_OK && point[0] == 0x1.8p-29f && point[1] == 0x1.111112p-2f);
    }

    {
        const double xyz[4][4] = {{0, 0, 0, 9}, {1, 0, 0, 9}, {0, 1, 0, 9}, {0, 0, 1, 9}};
        const deps_rows cloud = {xyz, 4, sizeof(xyz[0])};
        double vertices[4][3];
        deps_output points = {vertices, 0, 4, NULL, NULL};
        deps_output faces = {triangles, 0, 16, NULL, NULL};
        deps_quickhull_workspace *workspace = NULL;
        CHECK(deps_quickhull_workspace_create(&workspace) == DEPS_OK && workspace != NULL);
        CHECK(deps_bullet_hull(cloud, &points, &faces) == DEPS_OK);
        CHECK(points.size == 4 && faces.size == 4 && valid_triangles((const int (*)[3])triangles, 4, 0, 3));
        points.size = faces.size = 0;
        CHECK(deps_quickhull(cloud, workspace, &no_space, &no_space) == DEPS_OUT_OF_MEMORY);
        CHECK(deps_quickhull(cloud, workspace, &points, &faces) == DEPS_OK);
        CHECK(points.size == 4 && faces.size == 4 && valid_triangles((const int (*)[3])triangles, 4, 0, 3));
        CHECK(deps_quickhull(empty, workspace, &no_space, &no_space) == DEPS_OK);
        CHECK(deps_bullet_hull(empty, &no_space, &no_space) == DEPS_OK);
        deps_quickhull_workspace_destroy(workspace);
        deps_quickhull_workspace_destroy(NULL);
    }

    {
        const double a[3][3] = {{0, 0, 0}, {1, 0, 0}, {0, 1, 0}};
        const double b[3][3] = {{0, 0, 2}, {1, 0, 2}, {0, 1, 2}};
        const int face[3] = {0, 1, 2};
        const int sample_faces[3] = {0, 0, 0};
        const deps_mesh_view mesh_a = {{a, 3, sizeof(a[0])}, {face, 1, sizeof(face)}};
        const deps_mesh_view mesh_b = {{b, 3, sizeof(b[0])}, {face, 1, sizeof(face)}};
        const deps_sample_view samples_a = {mesh_a.points, sample_faces};
        const deps_sample_view samples_b = {mesh_b.points, sample_faces};
        const deps_sample_view no_samples = {empty, NULL};
        deps_score_workspace *workspace = NULL;
        double d = -1;
        CHECK(deps_score_workspace_create(&workspace) == DEPS_OK && workspace != NULL);
        CHECK(deps_min_point_distance(mesh_a.points, mesh_b.points, workspace, &d) == DEPS_OK && d == 2);
        CHECK(deps_min_point_distance(empty, mesh_b.points, workspace, &d) == DEPS_OK && d == DBL_MAX);
        CHECK(deps_min_point_distance(mesh_a.points, empty, workspace, &d) == DEPS_OK && d == sqrt(DBL_MAX));
        CHECK(deps_sampled_face_distance(mesh_a, samples_a, mesh_b, samples_b, workspace, &d) == DEPS_OK && d == 2);
        CHECK(deps_sampled_face_distance(mesh_a, samples_a, mesh_b, no_samples, NULL, &d) == DEPS_OK && d == DBL_MAX);
        deps_score_workspace_destroy(workspace);
        deps_score_workspace_destroy(NULL);
    }
    return 0;
}
