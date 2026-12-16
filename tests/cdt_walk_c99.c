#include "cdt_walk.h"

cdt_walk_hit walk_c99(const cdt_walk_point *points, const cdt_triangle_row *rows,
                     unsigned start, cdt_walk_point query)
{
    return cdt_walk_locate((const unsigned char *)points, (const unsigned char *)rows, start, query);
}
