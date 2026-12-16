#include "cdt_predicates.h"

/* Exercise the inline filter as C99 too, not just its refinement TU. */
double incircle_c99(const double *p)
{
    return cdt_incircle(p[0], p[1], p[2], p[3], p[4], p[5], p[6], p[7]);
}

double orient2d_c99(const double *p)
{
    return cdt_orient2d(p[0], p[1], p[2], p[3], p[4], p[5]);
}
