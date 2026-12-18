// Adapted from CDT CDTUtils.h and Triangulation.hpp at
// ec03b309fd18102ab1da069f2edf3b37be5d1fb3. See cdt.license.txt.
// SPDX-License-Identifier: MPL-2.0
#ifndef COACD_CDT_SUPER_TRIANGLE_H
#define COACD_CDT_SUPER_TRIANGLE_H

#include <float.h>
#include <math.h>
#include "cdt_bulk_order.h"
#include "../deps.h"

enum { CDT_SUPER_VERTICES = 3 };

/* Validate the borrowed points while collecting bounds. On ties keep the
   latest coordinate, including signed zero. Failure does not publish a box. */
static inline int cdt_super_bounds(const deps_xy *points, size_t count, cdt_bulk_box *out)
{
    cdt_bulk_box box = {{DBL_MAX, DBL_MAX}, {-DBL_MAX, -DBL_MAX}};
    for (size_t i = 0; i < count; ++i) {
        const double x = points[i].x, y = points[i].y;
        // Ordered checks reject NaN and infinity without a runtime classifier.
        if (!(fabs(x) <= DBL_MAX) || !(fabs(y) <= DBL_MAX)) return 0;
        box.min[0] = box.min[0] < x ? box.min[0] : x;
        box.max[0] = x < box.max[0] ? box.max[0] : x;
        box.min[1] = box.min[1] < y ? box.min[1] : y;
        box.max[1] = y < box.max[1] ? box.max[1] : y;
    }
    *out = box;
    return 1;
}

/* Preserve the pinned arithmetic for representable seeds. Reject a center
   that could stall radius correction, or a seed with nonfinite corners. */
static inline int cdt_super_triangle(cdt_bulk_box box, deps_xy out[CDT_SUPER_VERTICES])
{
    const double cx = (box.min[0] + box.max[0]) / 2.0;
    const double cy = (box.min[1] + box.max[1]) / 2.0;
    if (!(fabs(cx) <= DBL_MAX) || !(fabs(cy) <= DBL_MAX)) return 0;
    const double w = box.max[0] - box.min[0], h = box.max[1] - box.min[1];
    double radius = 2.0 * (w < h ? h : w);
    if (radius < 1.0) radius = 1.0;
    while (cy <= cy - radius) radius *= 2.0;
    const double outer = 2.0 * radius;
    const double shift = outer * 0.8660254037844386;
    const deps_xy a = {cx - shift, cy - radius}, b = {cx + shift, cy - radius}, c = {cx, cy + outer};
    if (!(fabs(a.x) <= DBL_MAX) || !(fabs(a.y) <= DBL_MAX) ||
        !(fabs(b.x) <= DBL_MAX) || !(fabs(c.y) <= DBL_MAX)) return 0;
    out[0] = a;
    out[1] = b;
    out[2] = c;
    return 1;
}

#endif
