#include "bench.h"
#include "tests/score_fixture.h"

/* Timing includes the whole deps call, including building the index.
   Warm cases reuse backing, not the tree. Fixtures stay outside timing. */
static score_fixture score_bench_a, score_bench_b;

static void score_prepare(const score_case *test)
{
    score_make_fixture(&score_bench_a, test->count_a, 0, 0, 1);
    score_make_fixture(&score_bench_b, test->count_b, 1, test->x_offset, test->scale);
}

static deps_status score_sample(const score_case *test, deps_score_workspace *workspace, double *result)
{
    return deps_sampled_face_distance(score_mesh(&score_bench_a), score_samples(&score_bench_a, test->count_a),
                                      score_mesh(&score_bench_b), score_samples(&score_bench_b, test->count_b),
                                      workspace, result);
}

BENCH(score_merge_gate_34, 64, 1024, 9,
    BENCH_BODY(
        score_prepare(&score_cases[2]);
        const deps_rows a = score_mesh(&score_bench_a).points, b = score_mesh(&score_bench_b).points;
        double value;
    ),
    BENCH_BODY(
        if (deps_min_point_distance(a, b, &value) != DEPS_OK) return (bench_result){0};
        BENCH_DO_NOT_OPTIMIZE(value);
    ),
    BENCH_BODY()
)

/* Larger strided-count pair gate, using the same fixture's coordinates as a
   point cloud. Sensitivity test, not a frequency claim about production gates. */
BENCH(score_merge_gate_257x263, 32, 256, 9,
    BENCH_BODY(
        const score_case *test = &score_cases[2];
        score_prepare(test);
        const deps_rows a = score_samples(&score_bench_a, test->count_a).points;
        const deps_rows b = score_samples(&score_bench_b, test->count_b).points;
        double value;
    ),
    BENCH_BODY(
        if (deps_min_point_distance(a, b, &value) != DEPS_OK) return (bench_result){0};
        BENCH_DO_NOT_OPTIMIZE(value);
    ),
    BENCH_BODY()
)

BENCH(score_faces_2000_fresh, 4, 64, 9,
    BENCH_BODY(
        const score_case *test = &score_cases[3];
        score_prepare(test);
        double value;
    ),
    BENCH_BODY(
        if (score_sample(test, NULL, &value) != DEPS_OK) return (bench_result){0};
        BENCH_DO_NOT_OPTIMIZE(value);
    ),
    BENCH_BODY()
)

BENCH(score_faces_2000_reused, 4, 64, 9,
    BENCH_BODY(
        const score_case *test = &score_cases[3];
        score_prepare(test);
        deps_score_workspace *workspace = NULL;
        if (deps_score_workspace_create(&workspace) != DEPS_OK) return (bench_result){0};
        double value;
    ),
    BENCH_BODY(
        if (score_sample(test, workspace, &value) != DEPS_OK) {
            deps_score_workspace_destroy(workspace);
            return (bench_result){0};
        }
        BENCH_DO_NOT_OPTIMIZE(value);
    ),
    BENCH_BODY(deps_score_workspace_destroy(workspace);)
)
