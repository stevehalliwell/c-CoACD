// Adapted from CDT CDT/include/portable_nth_element.hpp at
// ec03b309fd18102ab1da069f2edf3b37be5d1fb3, copied there from LLVM libc++
// at 4dde9ccef57d50e50620408a0b7a902f0aba803e (include/algorithm).
// SPDX-License-Identifier: Apache-2.0 WITH LLVM-exception
// See cdt_partition.license.txt.
#ifndef COACD_CDT_PARTITION_H
#define COACD_CDT_PARTITION_H

#include <stddef.h>
#include <string.h>

typedef struct cdt_axis_view {
    const unsigned char *points;
    size_t stride, offset;
} cdt_axis_view;

static inline double cdt_axis_coordinate(cdt_axis_view axis, unsigned id)
{
    double value;
    memcpy(&value, axis.points + axis.stride * id + axis.offset, sizeof(value));
    return value;
}

static inline int cdt_id_less(cdt_axis_view axis, unsigned a, unsigned b)
{
    return cdt_axis_coordinate(axis, a) < cdt_axis_coordinate(axis, b);
}

static inline void cdt_swap_ids(unsigned *a, unsigned *b)
{
    const unsigned value = *a;
    *a = *b;
    *b = value;
}

// Same stable three-element sort and swap count as the reference.
static inline unsigned cdt_sort3(unsigned *a, unsigned *b, unsigned *c, cdt_axis_view axis)
{
    if (!cdt_id_less(axis, *b, *a)) {
        if (!cdt_id_less(axis, *c, *b)) return 0;
        cdt_swap_ids(b, c);
        if (!cdt_id_less(axis, *b, *a)) return 1;
        cdt_swap_ids(a, b);
        return 2;
    }
    if (cdt_id_less(axis, *c, *b)) {
        cdt_swap_ids(a, c);
        return 1;
    }
    cdt_swap_ids(a, b);
    if (!cdt_id_less(axis, *c, *b)) return 1;
    cdt_swap_ids(b, c);
    return 2;
}

// Preconditions: [first,last) is a live ID span, nth is in [first,last],
// each ID addresses a point in the borrowed view, and the axis comparison
// is a strict weak order (no NaNs). Preserve the entire in-place permutation.
static inline void cdt_partition_ids(unsigned *first, unsigned *nth, unsigned *last, cdt_axis_view axis)
{
    while (nth != last) {
        const ptrdiff_t len = last - first;
        if (len < 2) return;
        if (len == 2) {
            if (cdt_id_less(axis, first[1], first[0])) cdt_swap_ids(first, first + 1);
            return;
        }
        if (len == 3) {
            cdt_sort3(first, first + 1, first + 2, axis);
            return;
        }
        if (len <= 7) {
            for (; first != last - 1; ++first) {
                unsigned *min = first;
                double min_coordinate = cdt_axis_coordinate(axis, *min);
                for (unsigned *k = first + 1; k != last; ++k) {
                    const double coordinate = cdt_axis_coordinate(axis, *k);
                    if (coordinate < min_coordinate) {
                        min = k;
                        min_coordinate = coordinate;
                    }
                }
                if (min != first) cdt_swap_ids(first, min);
            }
            return;
        }

        unsigned *median = first + len / 2;
        unsigned *i = first, *j = last - 1;
        unsigned swaps = cdt_sort3(first, median, j, axis);
        // Swaps may move the pivot ID, but do not change its coordinate.
        const double pivot = cdt_axis_coordinate(axis, *median);
        const double first_coordinate = cdt_axis_coordinate(axis, *first);
        if (!(first_coordinate < pivot)) {
            // First and pivot tie. Find a smaller element to guard the scan.
            do {
                --j;
            } while (i != j && !(cdt_axis_coordinate(axis, *j) < pivot));
            if (i == j) {
                // Pivot is the minimum. Group equal elements on the left.
                ++i;
                j = last - 1;
                if (!(first_coordinate < cdt_axis_coordinate(axis, *j))) {
                    while (i != j && !(first_coordinate < cdt_axis_coordinate(axis, *i))) ++i;
                    if (i == j) return;
                    cdt_swap_ids(i, j);
                    ++i;
                }
                if (i == j) return;
                for (;;) {
                    while (!(first_coordinate < cdt_axis_coordinate(axis, *i))) ++i;
                    do { --j; } while (first_coordinate < cdt_axis_coordinate(axis, *j));
                    if (i >= j) break;
                    cdt_swap_ids(i, j);
                    ++i;
                }
                if (nth < i) return;
                first = i;
                continue;
            }
            cdt_swap_ids(i, j);
            ++swaps;
        }

        ++i;
        if (i < j) {
            for (;;) {
                while (cdt_axis_coordinate(axis, *i) < pivot) ++i;
                do { --j; } while (!(cdt_axis_coordinate(axis, *j) < pivot));
                if (i >= j) break;
                cdt_swap_ids(i, j);
                ++swaps;
                if (median == i) median = j;
                ++i;
            }
        }
        if (i != median && pivot < cdt_axis_coordinate(axis, *i)) {
            cdt_swap_ids(i, median);
            ++swaps;
        }
        if (i == nth) return;
        if (!swaps) {
            // In the selected half, stop early if it is already sorted.
            unsigned *prev = nth < i ? first : i;
            unsigned *end = nth < i ? i : last;
            for (j = prev + 1; j != end; ++j, ++prev)
                if (cdt_id_less(axis, *j, *prev)) break;
            if (j == end) return;
        }
        if (nth < i) last = i;
        else first = i + 1;
    }
}

#endif
