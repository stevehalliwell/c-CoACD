/* Adapted from CoACD's threeyd::moeller subset of Tomas Akenine-Moeller's
   triangle intersection tests. Keep the float boolean path and tolerances.
   http://fileadmin.cs.lth.se/cs/Personal/Tomas_Akenine-Moller/code/tribox3.txt
   http://fileadmin.cs.lth.se/cs/Personal/Tomas_Akenine-Moller/code/tritri_isectline.txt */
#include "triangle_intersection.h"

#include <assert.h>
#include <float.h>
#include <math.h>
#include <stdbool.h>

static const float tolerance = 1e-6f;

/* The existing thresholds use 3 for pi and the polynomial below for sine. */
#define COPLANAR_ANGLE (3.0 / 180.0 * 0.1f)
#define TEST_ANGLE (3.0 / 180.0 * 60.0f)
#define TEST_SIN (TEST_ANGLE - TEST_ANGLE * TEST_ANGLE * TEST_ANGLE / 6.0 + \
    TEST_ANGLE * TEST_ANGLE * TEST_ANGLE * TEST_ANGLE * TEST_ANGLE / 120.0)
static const double coplanar_squared = COPLANAR_ANGLE * COPLANAR_ANGLE;
static const double test_squared = TEST_SIN * TEST_SIN;
#undef TEST_SIN
#undef TEST_ANGLE
#undef COPLANAR_ANGLE

static void cross(float out[3], const float a[3], const float b[3])
{
    out[0] = a[1] * b[2] - a[2] * b[1];
    out[1] = a[2] * b[0] - a[0] * b[2];
    out[2] = a[0] * b[1] - a[1] * b[0];
}

static float dot(const float a[3], const float b[3])
{
    return a[0] * b[0] + a[1] * b[1] + a[2] * b[2];
}

static float norm(const float v[3])
{
    return sqrtf(v[0] * v[0] + v[1] * v[1] + v[2] * v[2]);
}

static void normalize(float v[3])
{
    double length = norm(v);
    if (length > 1e-20) {
        v[0] /= length;
        v[1] /= length;
        v[2] /= length;
    }
}

static void sub(float out[3], const float a[3], const float b[3])
{
    out[0] = a[0] - b[0];
    out[1] = a[1] - b[1];
    out[2] = a[2] - b[2];
}

static void guarded_cross(float out[3], const float a[3], const float b[3])
{
    cross(out, a, b);
    if (fabsf(out[0]) < (fabsf(a[1] * b[2]) + fabsf(b[1] * a[2])) * FLT_EPSILON) out[0] = 0;
    if (fabsf(out[1]) < (fabsf(a[2] * b[0]) + fabsf(b[2] * a[0])) * FLT_EPSILON) out[1] = 0;
    if (fabsf(out[2]) < (fabsf(a[0] * b[1]) + fabsf(b[0] * a[1])) * FLT_EPSILON) out[2] = 0;
}

static void line_normal(float out[3], const float normal[3], float line[3])
{
    normalize(line);
    if (fabsf(dot(line, normal)) < 1e-8) {
        out[0] = normal[0]; out[1] = normal[1]; out[2] = normal[2];
        return;
    }
    const float a = fabsf(line[0]), b = fabsf(line[1]), c = fabsf(line[2]);
    const unsigned axis = a < b ? (a < c ? 0 : 2) : (b < c ? 1 : 2);
    const float basis[3] = {(float)(axis == 0), (float)(axis == 1), (float)(axis == 2)};
    cross(out, basis, line);
}

static void swap(float *a, float *b)
{
    const float saved = *a;
    *a = *b;
    *b = saved;
}

static bool projected_edges_hit(const float v0[3], const float u0[3], const float u1[3],
                                unsigned x, unsigned y, float ax, float ay)
{
    float bx = u0[x] - u1[x], by = u0[y] - u1[y];
    float cx = v0[x] - u0[x], cy = v0[y] - u0[y];
    const float f = ay * bx - ax * by;
    const float d = by * cx - bx * cy;
    if ((f > 0 && d >= 0 && d <= f) || (f < 0 && d <= 0 && d >= f)) {
        const float e = ax * cy - ay * cx;
        if (f > 0 ? (e >= 0 && e <= f) : (e <= 0 && e >= f)) return true;
    }
    /* Project collinear edges onto their wider axis. */
    if (fabsf(d) < 1e-10f && fabsf(f) < 1e-10f) {
        bx = -bx; by = -by;
        ax += cx; ay += cy;
        if (fabsf(by) > fabsf(bx)) {
            swap(&ax, &ay);
            swap(&bx, &by);
            swap(&cx, &cy);
        }
        if (cx < ax) swap(&ax, &cx);
        return ax < bx && cx > 0;
    }
    return false;
}

static bool projected_edge_hits_triangle(const float v0[3], const float v1[3],
                                         const float u0[3], const float u1[3], const float u2[3],
                                         unsigned x, unsigned y)
{
    const float ax = v1[x] - v0[x], ay = v1[y] - v0[y];
    return projected_edges_hit(v0, u0, u1, x, y, ax, ay) ||
           projected_edges_hit(v0, u1, u2, x, y, ax, ay) ||
           projected_edges_hit(v0, u2, u0, x, y, ax, ay);
}

static float projected_edge_side(const float v[3], const float u0[3], const float u1[3], unsigned x, unsigned y)
{
    const float a = u1[y] - u0[y], b = -(u1[x] - u0[x]);
    const float c = -a * u0[x] - b * u0[y];
    return a * v[x] + b * v[y] + c;
}

static bool projected_inside(const float v[3], const float u0[3], const float u1[3],
                             const float u2[3], unsigned x, unsigned y)
{
    const float d0 = projected_edge_side(v, u0, u1, x, y);
    const float d1 = projected_edge_side(v, u1, u2, x, y);
    const float d2 = projected_edge_side(v, u2, u0, x, y);
    return d0 * d1 > 0.0 && d0 * d2 > 0.0;
}

static bool coplanar_hit(const float n1[3], const float n2[3], const float v0[3], const float v1[3], const float v2[3],
                         const float u0[3], const float u1[3], const float u2[3])
{
    const float a = fabsf(n1[0]) + fabsf(n2[0]);
    const float b = fabsf(n1[1]) + fabsf(n2[1]);
    const float c = fabsf(n1[2]) + fabsf(n2[2]);
    /* Omit the strongest axis, preserving ties in the original comparisons. */
    const unsigned x = a > b && a > c ? 1 : 0;
    const unsigned y = (a > b ? a > c : !(c > b)) ? 2 : 1;
    return projected_edge_hits_triangle(v0, v1, u0, u1, u2, x, y) ||
           projected_edge_hits_triangle(v1, v2, u0, u1, u2, x, y) ||
           projected_edge_hits_triangle(v2, v0, u0, u1, u2, x, y) ||
           projected_inside(v0, u0, u1, u2, x, y) || projected_inside(u0, v0, v1, v2, x, y);
}

static void round_distances(const float original[3], float rounded[3])
{
    for (unsigned i = 0; i < 3; ++i) rounded[i] = fabsf(original[i]) < tolerance ? 0.0f : original[i];
}

static bool all_zero(const float d[3])
{
    return d[0] == 0 && d[1] == 0 && d[2] == 0;
}

static void restore_largest(const float original[3], float rounded[3])
{
    unsigned max = 0;
    for (unsigned i = 1; i < 3; ++i)
        if (fabsf(original[max]) < fabsf(original[i])) max = i;
    rounded[max] = original[max];
}

static float endpoint(float x0, float x1, float d0, float d1)
{
    assert(d0 != d1);
    const float w = d0 / (d0 - d1);
    const float clamped = w > 1.0f ? 1.0f : w < 0.0f ? 0.0f : w;
    return x0 + (x1 - x0) * clamped;
}

static bool interval(const float x[3], const float original[3], const float d[3], float d01, float d02, float out[2])
{
    assert(d[0] <= 0 || d[1] <= 0 || d[2] <= 0);
    assert(d[0] >= 0 || d[1] >= 0 || d[2] >= 0);
    assert(!all_zero(d));
    assert(d01 == d[0] * d[1] && d02 == d[0] * d[2]);

    /* Rounded distances choose the edge pair. Interpolate with original distances. */
    unsigned a, b, c;
    if (d01 > 0.0) {
        a = 2; b = 0; c = 1;
    } else if (d02 > 0.0f) {
        a = 1; b = 0; c = 2;
    } else if (d[1] * d[2] > 0.0f || d[0] != 0.0f) {
        a = 0; b = 1; c = 2;
    } else if (d[1] != 0.0f) {
        a = 1; b = 0; c = 2;
    } else if (d[2] != 0.0f) {
        a = 2; b = 0; c = 1;
    } else {
        return false;
    }
    out[0] = endpoint(x[a], x[b], original[a], original[b]);
    out[1] = endpoint(x[a], x[c], original[a], original[c]);
    if (out[1] < out[0]) swap(out, out + 1);
    return true;
}

triangle_intersection_result triangle_intersects(const float v0[3], const float v1[3], const float v2[3],
                                                 const float u0[3], const float u1[3], const float u2[3])
{
    float ev1[3], ev2[3], eu1[3], eu2[3], n1[3], n2[3];
    sub(ev1, v1, v0);
    sub(ev2, v2, v0);
    guarded_cross(n1, ev1, ev2);
    const bool n1_exists = norm(n1) > 0;
    normalize(n1);
    sub(eu1, u1, u0);
    sub(eu2, u2, u0);
    guarded_cross(n2, eu1, eu2);
    const bool n2_exists = norm(n2) > 0;
    normalize(n2);
    if (n1_exists && !n2_exists) line_normal(n2, n1, eu1);
    if (!n1_exists && n2_exists) line_normal(n1, n2, ev1);
    if (!n1_exists && !n2_exists) return TRIANGLE_NO_NORMALS;

    const float d1 = -dot(n1, v0);
    const float orig_du[3] = {dot(n1, u0) + d1, dot(n1, u1) + d1, dot(n1, u2) + d1};
    float du[3], d[3];
    round_distances(orig_du, du);
    cross(d, n1, n2);
    const float d_squared = d[0] * d[0] + d[1] * d[1] + d[2] * d[2];
    if (all_zero(du)) {
        if (d_squared < coplanar_squared * 100.0f || !n1_exists || !n2_exists)
            return coplanar_hit(n1, n1, u0, u1, u2, v0, v1, v2) ? TRIANGLE_INTERSECTS : TRIANGLE_SEPARATE;
        restore_largest(orig_du, du);
    }
    const float du01 = du[0] * du[1], du02 = du[0] * du[2];

    const float d2 = -dot(n2, u0);
    const float orig_dv[3] = {dot(n2, v0) + d2, dot(n2, v1) + d2, dot(n2, v2) + d2};
    float dv[3];
    round_distances(orig_dv, dv);
    if (all_zero(dv)) {
        if (d_squared < coplanar_squared * 100.0f || !n1_exists || !n2_exists)
            return coplanar_hit(n2, n2, v0, v1, v2, u0, u1, u2) ? TRIANGLE_INTERSECTS : TRIANGLE_SEPARATE;
        restore_largest(orig_dv, dv);
    }
    const float dv01 = dv[0] * dv[1], dv02 = dv[0] * dv[2];
    if ((du01 > 0 && du02 > 0) || (dv01 > 0 && dv02 > 0)) return TRIANGLE_SEPARATE;
    if (d_squared < coplanar_squared)
        return coplanar_hit(n1, n2, v0, v1, v2, u0, u1, u2) ? TRIANGLE_INTERSECTS : TRIANGLE_SEPARATE;
    if (d_squared < test_squared && !coplanar_hit(n1, n2, v0, v1, v2, u0, u1, u2)) return TRIANGLE_SEPARATE;

    const float a = fabsf(d[0]), b = fabsf(d[1]), c = fabsf(d[2]);
    const unsigned axis = a < b ? (b < c ? 2 : 1) : (a < c ? 2 : 0);
    const float vx[3] = {v0[axis], v1[axis], v2[axis]}, ux[3] = {u0[axis], u1[axis], u2[axis]};
    float vi[2], ui[2];
    if (!interval(vx, orig_dv, dv, dv01, dv02, vi) || !interval(ux, orig_du, du, du01, du02, ui))
        return TRIANGLE_UNRESOLVED_COPLANAR;
    return vi[1] < ui[0] - tolerance || ui[1] < vi[0] - tolerance ? TRIANGLE_SEPARATE : TRIANGLE_INTERSECTS;
}
