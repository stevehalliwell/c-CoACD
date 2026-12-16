// Adapted from William C. Lenthe's predicates.h in CDT at
// ec03b309fd18102ab1da069f2edf3b37be5d1fb3. See cdt_predicates.license.txt.
// SPDX-License-Identifier: BSD-3-Clause
#ifndef COACD_CDT_PREDICATES_H
#define COACD_CDT_PREDICATES_H

#include <float.h>
#include <math.h>

#if FLT_RADIX != 2 || DBL_MANT_DIG != 53 || DBL_MAX_EXP != 1024
#error CDT cap predicates require binary64
#endif

#define CDT_PREDICATE_EPSILON 0x1p-53

#ifdef __cplusplus
extern "C" {
#endif

double cdt_incircle_refine(double ax, double ay, double bx, double by, double cx, double cy,
                           double dx, double dy, double permanent);
double cdt_orient2d_refine(double ax, double ay, double bx, double by, double cx, double cy, double detsum);

#ifdef COACD_CDT_PREDICATE_TEST
extern unsigned long cdt_incircle_stages[4], cdt_orient2d_stages[4];
#define CDT_PREDICATE_EXIT(name, stage) (++cdt_ ## name ## _stages[stage])
#else
#define CDT_PREDICATE_EXIT(name, stage) ((void)0)
#endif

#ifdef __cplusplus
}
#endif

// Inline the common filter; keep bounded expansion storage off this path.
// Preserve the original expression grouping and target FP contraction.
static inline double cdt_incircle(double ax, double ay, double bx, double by,
                                  double cx, double cy, double dx, double dy)
{
    const double adx = ax - dx, bdx = bx - dx, cdx = cx - dx;
    const double ady = ay - dy, bdy = by - dy, cdy = cy - dy;
    const double bdxcdy = bdx * cdy, cdxbdy = cdx * bdy;
    const double cdxady = cdx * ady, adxcdy = adx * cdy;
    const double adxbdy = adx * bdy, bdxady = bdx * ady;
    const double alift = adx * adx + ady * ady;
    const double blift = bdx * bdx + bdy * bdy;
    const double clift = cdx * cdx + cdy * cdy;
    const double det = alift * (bdxcdy - cdxbdy) + blift * (cdxady - adxcdy) + clift * (adxbdy - bdxady);
    const double permanent = (fabs(bdxcdy) + fabs(cdxbdy)) * alift
                           + (fabs(cdxady) + fabs(adxcdy)) * blift
                           + (fabs(adxbdy) + fabs(bdxady)) * clift;
    const double bound = (10.0 + 96.0 * CDT_PREDICATE_EPSILON) * CDT_PREDICATE_EPSILON;
    if (fabs(det) >= fabs(bound * permanent)) {
        CDT_PREDICATE_EXIT(incircle, 0);
        return det;
    }
    return cdt_incircle_refine(ax, ay, bx, by, cx, cy, dx, dy, permanent);
}

static inline double cdt_orient2d(double ax, double ay, double bx, double by, double cx, double cy)
{
    const double acx = ax - cx, bcx = bx - cx;
    const double acy = ay - cy, bcy = by - cy;
    const double left = acx * bcy, right = acy * bcx;
    const double det = left - right;
    const double sum = fabs(left + right);
    const double bound = (3.0 + 16.0 * CDT_PREDICATE_EPSILON) * CDT_PREDICATE_EPSILON;
    // Same three early exits and determinant as CDT, with the common
    // error-bound check first. Keep the sign and zero exits on a miss.
    if (fabs(det) >= fabs(bound * sum) || (left < 0) != (right < 0) || left == 0 || right == 0) {
        CDT_PREDICATE_EXIT(orient2d, 0);
        return det;
    }
    return cdt_orient2d_refine(ax, ay, bx, by, cx, cy, sum);
}

#endif
