// Adapted from William C. Lenthe's predicates.h in CDT at
// ec03b309fd18102ab1da069f2edf3b37be5d1fb3. See cdt_incircle.license.txt.
// SPDX-License-Identifier: BSD-3-Clause
#ifndef COACD_CDT_INCIRCLE_H
#define COACD_CDT_INCIRCLE_H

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

#ifdef COACD_CDT_PREDICATE_TEST
extern unsigned long cdt_incircle_stages[4];
#define CDT_INCIRCLE_STAGE(i) (++cdt_incircle_stages[i])
#else
#define CDT_INCIRCLE_STAGE(i) ((void)0)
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
        CDT_INCIRCLE_STAGE(0);
        return det;
    }
    return cdt_incircle_refine(ax, ay, bx, by, cx, cy, dx, dy, permanent);
}

#endif
