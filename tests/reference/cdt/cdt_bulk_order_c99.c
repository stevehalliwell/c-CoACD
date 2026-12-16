#include "cdt_bulk_order.h"
#include "deps.h"

/* Bridges to the C++ reference runner. Keep the scheduler compiled as C99. */
unsigned bulk_capacity_c99(unsigned count)
{
    return cdt_bulk_capacity(count);
}

int bulk_schedule_c99(const deps_xy *points, unsigned count, const double *bounds, unsigned *pairs)
{
    enum { max_points = 16385 };
    unsigned ids[max_points + 2];
    cdt_bulk_task tasks[max_points / 2 + 3];
    const unsigned capacity = cdt_bulk_capacity(count);
    const cdt_bulk_box box = {{bounds[0], bounds[1]}, {bounds[2], bounds[3]}};
    const cdt_axis_view axes[2] = {
        {(const unsigned char *)points, sizeof(*points), offsetof(deps_xy, x)},
        {(const unsigned char *)points, sizeof(*points), offsetof(deps_xy, y)}
    };
    cdt_bulk_order order;
    if (!count || count > max_points) return 0;
    ids[0] = ids[count + 1] = UINT_MAX;
    tasks[0].parent = tasks[capacity + 1].parent = UINT_MAX;
    if (!cdt_bulk_begin(&order, ids + 1, count, tasks + 1, capacity, 3, count, box, axes)) return 0;
    for (unsigned i = 0; i < count; ++i)
        if (cdt_bulk_next(&order, pairs + 2 * i, pairs + 2 * i + 1) != 1) return 0;
    unsigned vertex = UINT_MAX, parent = UINT_MAX;
    return cdt_bulk_next(&order, &vertex, &parent) == 0 && vertex == UINT_MAX && parent == UINT_MAX &&
           ids[0] == UINT_MAX && ids[count + 1] == UINT_MAX &&
           tasks[0].parent == UINT_MAX && tasks[capacity + 1].parent == UINT_MAX;
}

int bulk_short_spans_c99(void)
{
    const deps_xy points[] = {{0, 0}, {0, 1}, {1, 0}};
    const cdt_axis_view axes[2] = {
        {(const unsigned char *)points, sizeof(*points), offsetof(deps_xy, x)},
        {(const unsigned char *)points, sizeof(*points), offsetof(deps_xy, y)}
    };
    const cdt_bulk_box box = {{0, 0}, {1, 1}};
    unsigned ids[] = {11, 12, 13};
    cdt_bulk_task task = {{{2, 2}, {2, 2}}, 14, 15, 16};
    cdt_bulk_order order = {0};
    if (cdt_bulk_begin(&order, ids, 2, &task, 1, 0, 3, box, axes) ||
        cdt_bulk_begin(&order, ids, 3, &task, 0, 0, 3, box, axes) ||
        cdt_bulk_begin(&order, ids, 3, &task, 1, UINT_MAX - 1, 3, box, axes)) return 0;
    if (task.parent != 16 || ids[0] != 11 || ids[1] != 12 || ids[2] != 13 || order.ids) return 0;
    if (!cdt_bulk_begin(&order, ids, 3, &task, 1, 0, 3, box, axes)) return 0;
    unsigned vertex = UINT_MAX, parent = UINT_MAX;
    return cdt_bulk_next(&order, &vertex, &parent) == -1 && vertex == UINT_MAX && parent == UINT_MAX;
}
