#include "cdt_constraint_fan.h"

int fan_edge_c99(const cdt_triangle_row *rows, unsigned start, unsigned a, unsigned b)
{
    return cdt_fan_has_edge((const unsigned char *)rows, start, a, b);
}

cdt_fan_hit fan_intersect_c99(const cdt_triangle_row *rows, const cdt_point2 *points,
                              unsigned start, unsigned a, cdt_point2 b, double tolerance)
{
    return cdt_fan_intersect((const unsigned char *)rows, (const unsigned char *)points,
                             start, a, points[a], b, tolerance);
}

void fan_pivot_c99(cdt_triangle_row *rows, unsigned *adjacent, unsigned v)
{
    cdt_fan_pivot((cdt_topology_view){(unsigned char *)rows, adjacent}, v);
}
