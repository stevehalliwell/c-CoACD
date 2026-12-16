#include "cdt_super_triangle.h"

int cdt_super_bounds_c99(const deps_xy *points, size_t count, cdt_bulk_box *box)
{
    return cdt_super_bounds(points, count, box);
}

int cdt_super_triangle_c99(cdt_bulk_box box, deps_xy out[3])
{
    return cdt_super_triangle(box, out);
}
