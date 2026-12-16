// Adapted from William C. Lenthe's predicates.h in CDT at
// ec03b309fd18102ab1da069f2edf3b37be5d1fb3. See cdt_predicates.license.txt.
// SPDX-License-Identifier: BSD-3-Clause
#include "cdt_predicates.h"

#include <stddef.h>
#include <string.h>

#ifdef COACD_CDT_PREDICATE_TEST
unsigned long cdt_incircle_stages[4], cdt_orient2d_stages[4];
#endif

static inline double plus_tail(double a, double b, double x)
{
    const double bv = x - a;
    const double av = x - bv;
    return (a - av) + (b - bv);
}

static inline double fast_plus_tail(double b, double x, double a)
{
    const double bv = x - a;
    return b - bv;
}

static inline double minus_tail(double a, double b, double x)
{
    const double bv = a - x;
    const double av = x + bv;
    return (a - av) + (bv - b);
}

#if defined(__FMA__) || defined(__FMA4__) || defined(__AVX2__) || (defined(FP_FAST_FMA) && defined(FP_FAST_FMAF))
#define CDT_PREDICATE_USE_FMA
static inline double mult_tail(double a, double b, double p)
{
    return fma(a, b, -p);
}
#else
typedef struct split_double { double hi, lo; } split_double;

static inline split_double split_double_at_27(double a)
{
    const double c = a * 0x1p27; // Pinned CDT uses 2^27, not 2^27+1.
    const double big = c - a;
    const double hi = c - big;
    const split_double split = {hi, a - hi};
    return split;
}

static inline double split_tail(split_double a, split_double b, double p)
{
    double y = p - (a.hi * b.hi);
    y -= a.lo * b.hi;
    y -= a.hi * b.lo;
    return (a.lo * b.lo) - y;
}

static inline double mult_tail(double a, double b, double p)
{
    return split_tail(split_double_at_27(a), split_double_at_27(b), p);
}
#endif

// The same four-term determinant and zero elision as CDT's TwoTwoDiff.
static size_t two_two_diff(double ax, double by, double ay, double bx, double *out)
{
    const double axby1 = ax * by, axby0 = mult_tail(ax, by, axby1);
    const double bxay1 = bx * ay, bxay0 = mult_tail(bx, ay, bxay1);
    const double i0 = axby0 - bxay0, x0 = minus_tail(axby0, bxay0, i0);
    const double j = axby1 + i0, t = plus_tail(axby1, i0, j);
    const double i1 = t - bxay1, x1 = minus_tail(t, bxay1, i1);
    const double x3 = j + i1, x2 = plus_tail(j, i1, x3);
    size_t n = 0;
    if (x0 != 0) out[n++] = x0;
    if (x1 != 0) out[n++] = x1;
    if (x2 != 0) out[n++] = x2;
    if (x3 != 0) out[n++] = x3;
    return n;
}

// All spans disjoint. Caller provides n+m doubles. Merge is stable by
// magnitude: equal terms from the first expansion precede the second.
static size_t expansion_sum(const double *e, size_t n, const double *f, size_t m, double *out)
{
    size_t i = 0, j = 0, k = 0;
    while (i != n && j != m)
        out[k++] = fabs(f[j]) < fabs(e[i]) ? f[j++] : e[i++];
    memcpy(out + k, e + i, (n - i) * sizeof(*out));
    memcpy(out + (k + (n - i)), f + j, (m - j) * sizeof(*out));
    if (!n || !m) return n + m;

    double q = out[0];
    double next = out[1] + q;
    double tail = fast_plus_tail(q, next, out[1]);
    q = next;
    k = 0;
    if (tail != 0) out[k++] = tail;
    for (i = 2; i != n + m; ++i) {
        const double term = out[i];
        next = q + term;
        tail = plus_tail(q, term, next);
        q = next;
        if (tail != 0) out[k++] = tail;
    }
    if (q != 0) out[k++] = q;
    return k;
}

static inline double expansion_estimate(const double *e, size_t n)
{
    double sum = 0;
    for (size_t i = 0; i != n; ++i) sum += e[i];
    return sum;
}

static const double result_bound = (3.0 + 8.0 * CDT_PREDICATE_EPSILON) * CDT_PREDICATE_EPSILON;

double cdt_orient2d_refine(double ax, double ay, double bx, double by, double cx, double cy, double detsum)
{
    const double acx = ax - cx, bcx = bx - cx;
    const double acy = ay - cy, bcy = by - cy;
    double base[4];
    const size_t nbase = two_two_diff(acx, bcy, acy, bcx, base);
    double det = expansion_estimate(base, nbase);
    const double epsilon = CDT_PREDICATE_EPSILON;
    const double bound_b = (2.0 + 12.0 * epsilon) * epsilon;
    if (fabs(det) >= fabs(bound_b * detsum)) {
        CDT_PREDICATE_EXIT(orient2d, 1);
        return det;
    }

    const double acxtail = minus_tail(ax, cx, acx), bcxtail = minus_tail(bx, cx, bcx);
    const double acytail = minus_tail(ay, cy, acy), bcytail = minus_tail(by, cy, bcy);
    if (acxtail == 0 && bcxtail == 0 && acytail == 0 && bcytail == 0) {
        CDT_PREDICATE_EXIT(orient2d, 1);
        return det;
    }

    const double bound_c = (9.0 + 64.0 * epsilon) * epsilon * epsilon;
    const double err = bound_c * detsum + result_bound * fabs(det);
    det += (acx * bcytail + bcy * acxtail) - (acy * bcxtail + bcx * acytail);
    if (fabs(det) >= fabs(err)) {
        CDT_PREDICATE_EXIT(orient2d, 2);
        return det;
    }

    double term[4], sum8[8], sum12[12], sum16[16];
    size_t nterm = two_two_diff(acxtail, bcy, acytail, bcx, term);
    const size_t n8 = expansion_sum(base, nbase, term, nterm, sum8);
    nterm = two_two_diff(acx, bcytail, acy, bcxtail, term);
    const size_t n12 = expansion_sum(sum8, n8, term, nterm, sum12);
    nterm = two_two_diff(acxtail, bcytail, acytail, bcxtail, term);
    const size_t n16 = expansion_sum(sum12, n12, term, nterm, sum16);
    CDT_PREDICATE_EXIT(orient2d, 3);
    return n16 ? sum16[n16 - 1] : 0.0;
}

// Scale without changing term order or rounding. Destination holds 2*n.
static size_t expansion_scale(const double *e, size_t n, double b, double *out)
{
    if (!n || b == 0) return 0;
#ifdef CDT_PREDICATE_USE_FMA
#define SCALE_TAIL(a, p) mult_tail(a, b, p)
#else
    const split_double b_split = split_double_at_27(b);
#define SCALE_TAIL(a, p) split_tail(split_double_at_27(a), b_split, p)
#endif
    double q = e[0] * b;
    double tail = SCALE_TAIL(e[0], q);
    size_t k = 0;
    if (tail != 0) out[k++] = tail;
    for (size_t i = 1; i != n; ++i) {
        const double ti = e[i] * b;
        const double ti_tail = SCALE_TAIL(e[i], ti);
        const double qi = q + ti_tail;
        tail = plus_tail(q, ti_tail, qi);
        if (tail != 0) out[k++] = tail;
        q = ti + qi;
        tail = fast_plus_tail(qi, q, ti);
        if (tail != 0) out[k++] = tail;
    }
#undef SCALE_TAIL
    if (q != 0) out[k++] = q;
    return k;
}

// Preserve (e*x)*(sign*x) + (e*y)*(sign*y); do not combine the scales.
// n <= 12. out holds 8*n terms.
static size_t lift(const double *e, size_t n, double x, double y, int negate, double *out)
{
    double scaled[24], xx[48], yy[48];
    size_t k = expansion_scale(e, n, x, scaled);
    const size_t nx = expansion_scale(scaled, k, negate ? -x : x, xx);
    k = expansion_scale(e, n, y, scaled);
    const size_t ny = expansion_scale(scaled, k, negate ? -y : y, yy);
    return expansion_sum(xx, nx, yy, ny, out);
}

static size_t minor_lift(const double *a, size_t na, const double *b, size_t nb,
                         const double *c, size_t nc, double x, double y, int negate, double *out)
{
    double ab[8], abc[12];
    const size_t nab = expansion_sum(a, na, b, nb, ab);
    const size_t n = expansion_sum(ab, nab, c, nc, abc);
    return lift(abc, n, x, y, negate, out);
}

static double incircle_exact(double ax, double ay, double bx, double by,
                             double cx, double cy, double dx, double dy)
{
    double ab[4], bc[4], cd[4], da[4], ac[4], bd[4], neg_ac[4], neg_bd[4];
    const size_t nab = two_two_diff(ax, by, bx, ay, ab);
    const size_t nbc = two_two_diff(bx, cy, cx, by, bc);
    const size_t ncd = two_two_diff(cx, dy, dx, cy, cd);
    const size_t nda = two_two_diff(dx, ay, ax, dy, da);
    const size_t nac = two_two_diff(ax, cy, cx, ay, ac);
    const size_t nbd = two_two_diff(bx, dy, dx, by, bd);
    for (size_t i = 0; i != nac; ++i) neg_ac[i] = -ac[i];
    for (size_t i = 0; i != nbd; ++i) neg_bd[i] = -bd[i];

    double u[96], v[96], left[192], right[192], det[384];
    size_t nu = minor_lift(bc, nbc, cd, ncd, neg_bd, nbd, ax, ay, 0, u);
    size_t nv = minor_lift(cd, ncd, da, nda, ac, nac, bx, by, 1, v);
    const size_t nl = expansion_sum(u, nu, v, nv, left);
    nu = minor_lift(da, nda, ab, nab, bd, nbd, cx, cy, 0, u);
    nv = minor_lift(ab, nab, bc, nbc, neg_ac, nac, dx, dy, 1, v);
    const size_t nr = expansion_sum(u, nu, v, nv, right);
    const size_t n = expansion_sum(left, nl, right, nr, det);
    return n ? det[n - 1] : 0.0;
}

double cdt_incircle_refine(double ax, double ay, double bx, double by, double cx, double cy,
                           double dx, double dy, double permanent)
{
    const double adx = ax - dx, bdx = bx - dx, cdx = cx - dx;
    const double ady = ay - dy, bdy = by - dy, cdy = cy - dy;
    double bc[4], ca[4], ab[4];
    const size_t nbc = two_two_diff(bdx, cdy, cdx, bdy, bc);
    const size_t nca = two_two_diff(cdx, ady, adx, cdy, ca);
    const size_t nab = two_two_diff(adx, bdy, bdx, ady, ab);

    double u[32], v[32], uv[64], fin[96];
    const size_t na_lift = lift(bc, nbc, adx, ady, 0, u);
    const size_t nb_lift = lift(ca, nca, bdx, bdy, 0, v);
    const size_t nuv = expansion_sum(u, na_lift, v, nb_lift, uv);
    const size_t nc_lift = lift(ab, nab, cdx, cdy, 0, u);
    const size_t n = expansion_sum(uv, nuv, u, nc_lift, fin);
    double det = expansion_estimate(fin, n);
    const double epsilon = CDT_PREDICATE_EPSILON;
    const double bound_b = (4.0 + 48.0 * epsilon) * epsilon;
    if (fabs(det) >= fabs(bound_b * permanent)) {
        CDT_PREDICATE_EXIT(incircle, 1);
        return det;
    }

    const double adxtail = minus_tail(ax, dx, adx), adytail = minus_tail(ay, dy, ady);
    const double bdxtail = minus_tail(bx, dx, bdx), bdytail = minus_tail(by, dy, bdy);
    const double cdxtail = minus_tail(cx, dx, cdx), cdytail = minus_tail(cy, dy, cdy);
    if (adxtail == 0 && bdxtail == 0 && cdxtail == 0 && adytail == 0 && bdytail == 0 && cdytail == 0) {
        CDT_PREDICATE_EXIT(incircle, 1);
        return det;
    }

    const double bound_c = (44.0 + 576.0 * epsilon) * epsilon * epsilon;
    const double err = bound_c * permanent + result_bound * fabs(det);
    det += ((adx * adx + ady * ady) * ((bdx * cdytail + cdy * bdxtail) - (bdy * cdxtail + cdx * bdytail))
         +  (bdx * cdy - bdy * cdx) * (adx * adxtail + ady * adytail) * 2.0)
         + ((bdx * bdx + bdy * bdy) * ((cdx * adytail + ady * cdxtail) - (cdy * adxtail + adx * cdytail))
         +  (cdx * ady - cdy * adx) * (bdx * bdxtail + bdy * bdytail) * 2.0)
         + ((cdx * cdx + cdy * cdy) * ((adx * bdytail + bdy * adxtail) - (ady * bdxtail + bdx * adytail))
         +  (adx * bdy - ady * bdx) * (cdx * cdxtail + cdy * cdytail) * 2.0);
    if (fabs(det) >= fabs(err)) {
        CDT_PREDICATE_EXIT(incircle, 2);
        return det;
    }
    CDT_PREDICATE_EXIT(incircle, 3);
    return incircle_exact(ax, ay, bx, by, cx, cy, dx, dy);
}
