#include "cdt_walk.h"

cdt_walk_hit walk_c99(const cdt_point2 *points, const cdt_triangle_row *rows,
                     unsigned start, cdt_point2 query)
{
    return cdt_walk_locate((const unsigned char *)points, (const unsigned char *)rows, start, query);
}
