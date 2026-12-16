// Adapted from walkTriangles and walkingSearchTrianglesAt in CDT at
// ec03b309fd18102ab1da069f2edf3b37be5d1fb3. See ../../3rd/cdt/LICENSE.
// SPDX-License-Identifier: MPL-2.0
#ifndef COACD_CDT_WALK_H
#define COACD_CDT_WALK_H

#include <limits.h>
#include <stddef.h>
#include <stdint.h>
#include <string.h>
#include "cdt_predicates.h"

typedef struct cdt_walk_point {
    double x, y;
} cdt_walk_point;

typedef struct cdt_walk_row {
    unsigned vertices[3], neighbors[3];
} cdt_walk_row;

typedef struct cdt_walk_hit {
    unsigned first, second;
} cdt_walk_hit;

static inline uint64_t cdt_walk_random(uint64_t *state)
{
    uint64_t z = (*state += UINT64_C(0x9e3779b97f4a7c15));
    z = (z ^ (z >> 30)) * UINT64_C(0xbf58476d1ce4e5b9);
    z = (z ^ (z >> 27)) * UINT64_C(0x94d049bb133111eb);
    return z ^ (z >> 31);
}

static inline cdt_walk_point cdt_walk_read_point(const unsigned char *points, unsigned id)
{
    cdt_walk_point p;
    memcpy(&p, points + id * sizeof(p), sizeof(p));
    return p;
}

/* Borrow immutable CCW triangles and points with the layouts above. The
   caller verifies the row layouts when borrowing from C++. Adjacency and
   IDs must be valid, and UINT_MAX marks a boundary or missing hit. */
static inline cdt_walk_hit cdt_walk_locate(const unsigned char *points, const unsigned char *triangles,
                                           unsigned start, cdt_walk_point query)
{
    uint64_t state = 0;
    unsigned triangle = start;
    for (;;) {
        cdt_walk_row row;
        memcpy(&row, triangles + triangle * sizeof(row), sizeof(row));
        unsigned edge = (unsigned)(cdt_walk_random(&state) % 3);
        unsigned on_edge = 0;
        int outside = 0, moved = 0;
        for (unsigned step = 0; step < 3; ++step) {
            const unsigned next = edge == 2 ? 0 : edge + 1;
            const cdt_walk_point a = cdt_walk_read_point(points, row.vertices[edge]);
            const cdt_walk_point b = cdt_walk_read_point(points, row.vertices[next]);
            const double det = cdt_orient2d(a.x, a.y, b.x, b.y, query.x, query.y);
            if (det < 0) {
                const unsigned neighbor = row.neighbors[edge];
                if (neighbor != UINT_MAX) {
                    triangle = neighbor;
                    moved = 1;
                    break;
                }
                outside = 1;
            } else if (!(det > 0)) {
                on_edge |= 1u << edge;
            }
            edge = next;
        }
        if (moved) continue;

        // The terminal iteration saw all three edges. Right-of-boundary or
        // at least two on-line edges gives the same decline as CDT's rescan.
        cdt_walk_hit hit = {UINT_MAX, UINT_MAX};
        if (!outside && !(on_edge & (on_edge - 1))) {
            hit.first = triangle;
            if (on_edge) hit.second = row.neighbors[on_edge == 1 ? 0 : on_edge == 2 ? 1 : 2];
        }
        return hit;
    }
}

#endif
