// Adapted from CDT Triangulation.hpp and CDTUtils.hpp at
// ec03b309fd18102ab1da069f2edf3b37be5d1fb3. See ../../3rd/cdt/LICENSE.
// SPDX-License-Identifier: MPL-2.0
#ifndef COACD_CDT_SEGMENT_H
#define COACD_CDT_SEGMENT_H

#include <math.h>
#include "cdt_predicates.h"
#include "cdt_triangle_rows.h"

typedef enum cdt_segment_side {
    CDT_SEGMENT_RIGHT = -1,
    CDT_SEGMENT_ON_LINE,
    CDT_SEGMENT_LEFT,
} cdt_segment_side;

static inline double cdt_segment_tolerance(cdt_point2 a, cdt_point2 b)
{
    const double dx = b.x - a.x, dy = b.y - a.y;
    return 5e-17 * sqrt(dx * dx + dy * dy);
}

static inline double cdt_segment_orientation(cdt_point2 a, cdt_point2 b, cdt_point2 p)
{
    return cdt_orient2d(a.x, a.y, b.x, b.y, p.x, p.y);
}

static inline cdt_segment_side cdt_segment_classify(cdt_point2 a, cdt_point2 b, cdt_point2 p, double tolerance)
{
    const double orientation = cdt_segment_orientation(a, b, p);
    if (orientation < -tolerance) return CDT_SEGMENT_RIGHT;
    if (orientation > tolerance) return CDT_SEGMENT_LEFT;
    return CDT_SEGMENT_ON_LINE;
}

static inline double cdt_segment_parameter(cdt_point2 a, cdt_point2 b, cdt_point2 c, cdt_point2 d)
{
    const double a_cd = cdt_segment_orientation(c, d, a);
    const double b_cd = cdt_segment_orientation(c, d, b);
    return a_cd / (a_cd - b_cd);
}

static inline double cdt_segment_lerp(double a, double b, double t)
{
    return (1 - t) * a + t * b;
}

/* Proper crossings only. Each coordinate uses the shorter projection,
   including CDT's choice of CD on a tie. Compute only the parameters used. */
static inline cdt_point2 cdt_segment_intersection(cdt_point2 a, cdt_point2 b, cdt_point2 c, cdt_point2 d)
{
    const int x_ab = fabs(a.x - b.x) < fabs(c.x - d.x);
    const int y_ab = fabs(a.y - b.y) < fabs(c.y - d.y);
    const double t_ab = x_ab || y_ab ? cdt_segment_parameter(a, b, c, d) : 0;
    const double t_cd = !x_ab || !y_ab ? cdt_segment_parameter(c, d, a, b) : 0;
    const cdt_point2 hit = {
        x_ab ? cdt_segment_lerp(a.x, b.x, t_ab) : cdt_segment_lerp(c.x, d.x, t_cd),
        y_ab ? cdt_segment_lerp(a.y, b.y, t_ab) : cdt_segment_lerp(c.y, d.y, t_cd),
    };
    return hit;
}

#endif
