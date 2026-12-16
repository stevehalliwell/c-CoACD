#include "cdt_segment.h"

cdt_point2 cdt_crossing_c99(cdt_point2 a, cdt_point2 b, cdt_point2 c, cdt_point2 d)
{
    return cdt_segment_intersection(a, b, c, d);
}

double cdt_tolerance_c99(cdt_point2 a, cdt_point2 b)
{
    return cdt_segment_tolerance(a, b);
}

int cdt_side_c99(cdt_point2 a, cdt_point2 b, cdt_point2 p, double tolerance)
{
    return cdt_segment_classify(a, b, p, tolerance);
}
