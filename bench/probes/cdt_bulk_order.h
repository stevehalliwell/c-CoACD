// Adapted from CDT CDT/include/Triangulation.hpp at
// ec03b309fd18102ab1da069f2edf3b37be5d1fb3. See ../../3rd/cdt/LICENSE.
// SPDX-License-Identifier: MPL-2.0
#ifndef COACD_CDT_BULK_ORDER_H
#define COACD_CDT_BULK_ORDER_H

#include <limits.h>
#include "cdt_partition.h"
#include "cdt_ring.h"

typedef struct cdt_bulk_box {
    double min[2], max[2];
} cdt_bulk_box;

typedef struct cdt_bulk_task {
    cdt_bulk_box box;
    unsigned first, last, parent;
} cdt_bulk_task;

typedef struct cdt_bulk_order {
    unsigned *ids;
    cdt_bulk_task *tasks;
    cdt_ring ring;
    cdt_axis_view axes[2];
} cdt_bulk_order;

/* Same count as CDT's floating-point formula. A full tree ending one
   layer before the deepest layer has width power/2 and power-1 nodes. */
static inline unsigned cdt_bulk_capacity(unsigned count)
{
    if (!count) return 0;
    unsigned power = 1;
    for (unsigned n = count; n > 1; n /= 2) power *= 2;
    const unsigned deepest = count - (power - 1);
    return deepest > power / 2 ? deepest : power / 2;
}

/* Spans are disjoint and already have live rows. Point coordinates must
   stay unchanged while scheduling; axes cover each ID in the input range.
   A short ID span, empty task span or invalid range leaves storage untouched. */
static inline int cdt_bulk_begin(cdt_bulk_order *order, unsigned *ids, size_t id_capacity,
                                 cdt_bulk_task *tasks, size_t task_capacity, unsigned first_id,
                                 unsigned count, cdt_bulk_box box, const cdt_axis_view axes[2])
{
    if (!count || count - 1 > UINT_MAX - first_id || !ids || !tasks || id_capacity < count ||
        !task_capacity) return 0;
    /* The caller reserves cdt_bulk_capacity(count) tasks. A smaller span
       is only useful to exercise the checked overflow path in isolation. */
    order->ids = ids;
    order->tasks = tasks;
    order->ring.capacity = task_capacity;
    order->ring.count = 1;
    order->ring.head = 0;
    order->ring.tail = task_capacity > 1 ? 1 : 0;
    order->axes[0] = axes[0];
    order->axes[1] = axes[1];
    for (unsigned i = 0; i < count; ++i) ids[i] = first_id + i;
    tasks[0].box = box;
    tasks[0].first = 0;
    tasks[0].last = count;
    tasks[0].parent = 0;
    return 1;
}

/* Return 1 and publish a (vertex,parent) pair, 0 when empty, -1 on overflow.
   On overflow discard the schedule. The pair is only written on success. */
static inline int cdt_bulk_next(cdt_bulk_order *order, unsigned *vertex, unsigned *parent)
{
    size_t slot;
    if (!cdt_ring_pop(&order->ring, &slot)) return 0;
    const cdt_bulk_task task = order->tasks[slot];
    const unsigned length = task.last - task.first;
    const unsigned middle = task.first + length / 2;
    if (length > 1) {
        const double width = task.box.max[0] - task.box.min[0];
        const double height = task.box.max[1] - task.box.min[1];
        const unsigned dimension = width >= height ? 0 : 1;
        const cdt_axis_view axis = order->axes[dimension];
        cdt_partition_ids(order->ids + task.first, order->ids + middle, order->ids + task.last, axis);
        const double split = cdt_axis_coordinate(axis, order->ids[middle]);

        if (!cdt_ring_push(&order->ring, &slot)) return -1;
        cdt_bulk_task *child = order->tasks + slot;
        child->box = task.box;
        child->box.max[dimension] = split;
        child->first = task.first;
        child->last = middle;
        child->parent = order->ids[middle];
        if (middle + 1 < task.last) {
            if (!cdt_ring_push(&order->ring, &slot)) return -1;
            child = order->tasks + slot;
            child->box = task.box;
            child->box.min[dimension] = split;
            child->first = middle + 1;
            child->last = task.last;
            child->parent = order->ids[middle];
        }
    }
    *vertex = order->ids[middle];
    *parent = task.parent;
    return 1;
}

#endif
