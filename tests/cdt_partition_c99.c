#include "cdt_partition.h"
#include "deps.h"

/* Bridge to the C++ oracle runner; compile this TU as strict C99. */
void partition_c99(unsigned *ids, size_t count, size_t nth, const deps_xy *points, int y_axis)
{
    const cdt_axis_view view = {(const unsigned char *)points, sizeof(*points),
                                y_axis ? offsetof(deps_xy, y) : offsetof(deps_xy, x)};
    cdt_partition_ids(ids, ids + nth, ids + count, view);
}
