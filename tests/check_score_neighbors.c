#include "score_neighbors.h"
#include "tests/score_fixture.h"

#include <float.h>
#include <inttypes.h>
#include <math.h>
#include <stdio.h>
#include <string.h>

/* Check exact ordered results against frozen digests and check the distance
   multiset and every returned ID independently by scan. --tsv emits raw rows
   for an external differential instead of checking the frozen hashes. */
enum { probe_points = 4096, probe_queries = 192 };
static double target[probe_points][5], query[probe_queries][5];
static score_neighbors results[probe_queries];
static score_fixture surface;
static uint32_t seed;
static int emit_tsv;

/* Frozen pre-removal reference, Zig 0.17.0, Windows x86-64. Hash the result count, then
   ordered (ID, squared-distance bits) as little-endian uint64_t fields. */
static const struct oracle { const char *name; uint64_t one, ten; } expected[] = {
    {"empty", UINT64_C(0xa8c7f832281a39c5), UINT64_C(0xa8c7f832281a39c5)},
    {"singleton", UINT64_C(0xaa1a98a5d0b02209), UINT64_C(0xaa1a98a5d0b02209)},
    {"fewer-than-k", UINT64_C(0x3d96f550dfc86538), UINT64_C(0x46df97d1c3eebb19)},
    {"leaf-at-limit", UINT64_C(0x3d96f550dfc86538), UINT64_C(0xb1e72c7b8c464d5e)},
    {"one-split", UINT64_C(0x4597ea27fbdb1219), UINT64_C(0x61bc45c1773e5005)},
    {"cutoff-tie", UINT64_C(0xafe13348deb027bd), UINT64_C(0xc4ffddf057c68112)},
    {"multi-leaf-ties", UINT64_C(0x0a0781655f62e479), UINT64_C(0x545b620540c7eb03)},
    {"all-identical", UINT64_C(0x90c5317d546698be), UINT64_C(0xfdc7391f1a2455a8)},
    {"random-volume", UINT64_C(0xc4152e6a42d189bc), UINT64_C(0x75a2c4c884c6d636)},
    {"thin-plane", UINT64_C(0xbefdc69719334110), UINT64_C(0x76cd3fde37db4d9c)},
    {"sampled-surface", UINT64_C(0x916903f2841b0bb8), UINT64_C(0x038a925417c2dc24)},
};

static uint64_t hash_u64(uint64_t hash, uint64_t word)
{
    for (unsigned i = 0; i < 8; ++i) {
        hash = (hash ^ (word & 255)) * UINT64_C(1099511628211);
        word >>= 8;
    }
    return hash;
}

static uint32_t random_word(void)
{
    seed = seed * UINT32_C(1664525) + UINT32_C(1013904223);
    return seed;
}

static double norm(const double *a, const double *b)
{
    double squared = 0;
    for (int axis = 0; axis < 3; ++axis) {
        const double delta = a[axis] - b[axis];
        squared += delta * delta;
    }
    return squared;
}

static int equal_distance(double a, double b)
{
    return a == b || fabs(a - b) <= 8 * DBL_EPSILON * fmax(a, b);
}

static uint64_t bits(double x)
{
    uint64_t result;
    memcpy(&result, &x, sizeof(result));
    return result;
}

static int compare_batch(const char *name, size_t count, size_t query_count, size_t k)
{
    const deps_rows rows = {count ? target : NULL, count, sizeof(target[0])};
    const deps_rows queries = {query, query_count, sizeof(query[0])};
    if (score_probe_neighbors(rows, queries, k, results) != DEPS_OK) return 1;
    const size_t expected_count = k < count ? k : count;
    uint64_t hash = UINT64_C(14695981039346656037);
    for (size_t i = 0; i < query_count; ++i) {
        const score_neighbors *out = &results[i];
        if (out->count != expected_count) return 1;
        double best[10];
        for (size_t j = 0; j < k; ++j) best[j] = DBL_MAX;
        for (size_t j = 0; j < count; ++j) {
            const double distance = norm(query[i], target[j]);
            for (size_t at = 0; at < k; ++at) {
                if (distance >= best[at]) continue;
                for (size_t tail = k - 1; tail > at; --tail) best[tail] = best[tail - 1];
                best[at] = distance;
                break;
            }
        }
        hash = hash_u64(hash, out->count);
        if (emit_tsv) printf("%s\t%zu\t%zu\t%zu", name, k, i, out->count);
        for (size_t j = 0; j < out->count; ++j) {
            if (out->ids[j] >= count || !equal_distance(norm(query[i], target[out->ids[j]]), out->squared[j]) ||
                !equal_distance(best[j], out->squared[j]) || (j && out->squared[j] < out->squared[j - 1])) return 1;
            for (size_t prev = 0; prev < j; ++prev) if (out->ids[prev] == out->ids[j]) return 1;
            const uint64_t square_bits = bits(out->squared[j]);
            hash = hash_u64(hash_u64(hash, out->ids[j]), square_bits);
            if (emit_tsv) printf("\t%zu:%016" PRIx64, out->ids[j], square_bits);
        }
        if (emit_tsv) puts("");
    }
    if (emit_tsv) return 0;
    for (size_t i = 0; i < sizeof(expected) / sizeof(*expected); ++i) {
        if (strcmp(expected[i].name, name)) continue;
        if (hash == (k == 1 ? expected[i].one : expected[i].ten)) return 0;
        // Non-dyadic distances also have a frozen x86-64 Linux baseline-target
        // result. All other cases matched between both original builds.
        if (!strcmp(name, "random-volume") &&
            hash == (k == 1 ? UINT64_C(0x355ba2c67f511b35) : UINT64_C(0x2763f3b5d1a2b890))) return 0;
        fprintf(stderr, "Ordered %zu-NN digest changed in %s: %016" PRIx64 "\n", k, name, hash);
        return 1;
    }
    return 1;
}

static int check_batch(const char *name, size_t size, size_t query_count)
{
    if (!compare_batch(name, size, query_count, 1) && !compare_batch(name, size, query_count, 10)) return 0;
    fprintf(stderr, "Nearest-neighbor count, row ID, or distance mismatch in %s\n", name);
    return 1;
}

int main(int argc, char **argv)
{
    emit_tsv = argc == 2 && !strcmp(argv[1], "--tsv");
    if (argc != 1 && !emit_tsv) {
        fputs("Usage: check_score_neighbors [--tsv]\n", stderr);
        return 2;
    }
    if (check_batch("empty", 0, 1)) return 1;
    for (size_t i = 0; i < 33; ++i) {
        target[i][0] = (i & 1) ? 1 : -1;
        target[i][1] = (i & 2) ? +0.0 : -0.0;
    }
    query[1][0] = 1;
    query[2][0] = -1;
    if (check_batch("singleton", 1, 3) || check_batch("fewer-than-k", 9, 3) ||
        check_batch("leaf-at-limit", 10, 3) || check_batch("one-split", 11, 3) ||
        check_batch("cutoff-tie", 13, 3) || check_batch("multi-leaf-ties", 33, 3)) return 1;

    for (size_t i = 0; i < 127; ++i) {
        target[i][0] = 1;
        target[i][1] = 0;
        target[i][2] = 0;
    }
    if (check_batch("all-identical", 127, 3)) return 1;
    seed = UINT32_C(809366);
    for (size_t i = 0; i < probe_points; ++i) {
        for (int axis = 0; axis < 3; ++axis) target[i][axis] = (double)(random_word() >> 10) / 131071.0 - 16;
        target[i][3] = 10000;
        target[i][4] = -10000;
    }
    for (size_t i = 0; i < probe_queries; ++i) {
        for (int axis = 0; axis < 3; ++axis) query[i][axis] = (double)(random_word() >> 10) / 109453.0 - 20;
        query[i][3] = -50000;
        query[i][4] = 25000;
    }
    if (check_batch("random-volume", probe_points, probe_queries)) return 1;
    for (size_t i = 0; i < probe_points; ++i) {
        target[i][1] *= 0x1p-27;
        target[i][2] = 0;
    }
    for (size_t i = 0; i < probe_queries; ++i) {
        query[i][1] *= 0x1p-25;
        query[i][2] = 0;
    }
    if (check_batch("thin-plane", 2000, probe_queries)) return 1;
    score_make_fixture(&surface, 2000, 1, 0.1875, 0.875);
    for (size_t i = 0; i < 2000; ++i) memcpy(target[i], surface.samples[i], sizeof(surface.samples[i]));
    for (size_t i = 0; i < probe_queries; ++i) {
        memcpy(query[i], surface.samples[(i * 101) % 2000], sizeof(surface.samples[i]));
        if (i % 2) query[i][0] += 0.125;
    }
    return check_batch("sampled-surface", 2000, probe_queries);
}
