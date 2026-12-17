/*
Copyright (c) 2011 Ole Kniemeyer, MAXON, www.maxon.net

This software is provided 'as-is', without any express or implied warranty.
In no event will the authors be held liable for any damages arising from the use of this software.
Permission is granted to anyone to use this software for any purpose,
including commercial applications, and to alter it and redistribute it freely,
subject to the following restrictions:

1. The origin of this software must not be misrepresented; you must not claim that you wrote the original software. If you use this software in a product, an acknowledgment in the product documentation would be appreciated but is not required.
2. Altered source versions must be plainly marked as such, and must not be misrepresented as being the original software.
3. This notice may not be removed or altered from any source distribution.
*/

// CoACD adaptation of Bullet's unshrunk Preparata–Hong hull. Use caller
// scratch and emit directly in the original vertex and face order.
#include "deps.h"

#include <assert.h>
#include <stdbool.h>
#include <stdint.h>
#include <string.h>

#define ALIGNMENT(T) offsetof(struct align_##T, value)
#define ALIGN_TAG(T) struct align_##T { char pad; T value; }

typedef struct Arena {
    unsigned char *data;
    size_t capacity, used, peak;
} Arena;

static void *take(Arena *arena, size_t count, size_t width, size_t alignment)
{
    const size_t pad = (alignment - arena->used % alignment) % alignment;
    const size_t available = arena->capacity - arena->used;
    if (pad > available || count > (available - pad) / width) return NULL;
    void *result = arena->data + arena->used + pad;
    arena->used += pad + count * width;
    if (arena->peak < arena->used) arena->peak = arena->used;
    return result;
}

// Convex hull implementation based on Preparata and Hong
// Ole Kniemeyer, MAXON Computer GmbH
typedef struct Point64 { int64_t x, y, z; } Point64;
typedef struct Point32 { int32_t x, y, z; } Point32;
typedef float Float3[3];

static inline bool point_zero(Point64 p) { return p.x == 0 && p.y == 0 && p.z == 0; }
static inline bool point_equal(Point32 a, Point32 b) { return a.x == b.x && a.y == b.y && a.z == b.z; }
static inline Point32 point_sub(Point32 a, Point32 b) { return (Point32){a.x - b.x, a.y - b.y, a.z - b.z}; }
static inline Point64 cross32(Point32 a, Point32 b)
{
    return (Point64){a.y * b.z - a.z * b.y, a.z * b.x - a.x * b.z, a.x * b.y - a.y * b.x};
}
static inline Point64 cross_mixed(Point32 a, Point64 b)
{
    return (Point64){a.y * b.z - a.z * b.y, a.z * b.x - a.x * b.z, a.x * b.y - a.y * b.x};
}
static inline int64_t dot32(Point32 a, Point32 b) { return a.x * b.x + a.y * b.y + a.z * b.z; }
static inline int64_t dot_mixed(Point32 a, Point64 b) { return a.x * b.x + a.y * b.y + a.z * b.z; }
static inline int64_t dot64(Point64 a, Point64 b) { return a.x * b.x + a.y * b.y + a.z * b.z; }

typedef struct WideProduct { uint64_t high, low; } WideProduct;

// Multiply in 32-bit limbs. No non-C99 128-bit type is needed.
static WideProduct multiply_wide(uint64_t a, uint64_t b)
{
    const uint64_t al = (uint32_t)a, ah = a >> 32;
    const uint64_t bl = (uint32_t)b, bh = b >> 32;
    const uint64_t p00 = al * bl, p01 = al * bh, p10 = ah * bl;
    const uint64_t middle = (p00 >> 32) + (uint32_t)p01 + (uint32_t)p10;
    return (WideProduct){ah * bh + (p01 >> 32) + (p10 >> 32) + (middle >> 32),
                         (middle << 32) | (uint32_t)p00};
}

typedef struct Rational64 { uint64_t numerator, denominator; int32_t sign; } Rational64;

static inline Rational64 rational(int64_t num, int64_t den)
{
    return (Rational64){num < 0 ? 0 - (uint64_t)num : (uint64_t)num,
                        den < 0 ? 0 - (uint64_t)den : (uint64_t)den,
                        ((num > 0) - (num < 0)) * (den < 0 ? -1 : 1)};
}
static inline bool is_negative_infinity(Rational64 a) { return a.sign < 0 && a.denominator == 0; }
static inline bool is_nan(Rational64 a) { return a.sign == 0 && a.denominator == 0; }
static int32_t compare_rational(Rational64 a, Rational64 b)
{
    if (a.sign != b.sign) return a.sign - b.sign;
    if (a.sign == 0) return 0;
    const WideProduct lhs = multiply_wide(a.numerator, b.denominator);
    const WideProduct rhs = multiply_wide(a.denominator, b.numerator);
    return a.sign * (lhs.high == rhs.high ? (lhs.low > rhs.low) - (lhs.low < rhs.low)
                                         : (lhs.high > rhs.high) - (lhs.high < rhs.high));
}

typedef struct Edge Edge;
typedef struct Vertex {
    struct Vertex *next, *prev;
    Edge *edges;
    Point32 point;
    int32_t copy;
} Vertex;

struct Edge {
    Edge *next, *prev;
    Vertex *target;
    int32_t copy, reverse_offset;
};

typedef struct EdgePair { Edge sides[2]; } EdgePair;
static inline Edge *reverse_edge(Edge *edge) { return edge + edge->reverse_offset; }
static inline const Edge *reverse_const_edge(const Edge *edge) { return edge + edge->reverse_offset; }
static void link(Edge *edge, Edge *next)
{
    assert(reverse_edge(edge)->target == reverse_edge(next)->target);
    edge->next = next;
    next->prev = edge;
}

typedef struct IntermediateHull {
    Vertex* minXy;
    Vertex* maxXy;
    Vertex* minYx;
    Vertex* maxYx;
} IntermediateHull;

typedef enum Orientation { NONE,
    CLOCKWISE,
    COUNTER_CLOCKWISE } Orientation;

typedef struct Grid {
    Float3 scaling, center;
    int32_t minAxis, medAxis, maxAxis;
} Grid;

typedef struct HullState {
    Arena *arena;
    Grid *grid;
    Vertex *originalVertices;
    Edge *recycled;
    bool exhausted;
    int32_t mergeStamp;
    Vertex *vertexList;
} HullState;

typedef struct PreparedHull {
    Grid grid;
    Vertex *head;
    Edge *faces;
    deps_hull_counts counts;
    size_t bytes_used;
} PreparedHull;

ALIGN_TAG(PreparedHull);
ALIGN_TAG(Point32);
ALIGN_TAG(Vertex);
ALIGN_TAG(EdgePair);
ALIGN_TAG(double);
ALIGN_TAG(int);

static void merge(HullState *state, IntermediateHull *h0, IntermediateHull *h1);

static void removeEdgePair(HullState *state, Edge* edge)
{
    Edge* n = edge->next;
    Edge* r = reverse_edge(edge);

    assert(edge->target && r->target);

    if (n != edge) {
        n->prev = edge->prev;
        edge->prev->next = n;
        r->target->edges = n;
    }
    else {
        r->target->edges = NULL;
    }

    n = r->next;

    if (n != r) {
        n->prev = r->prev;
        r->prev->next = n;
        edge->target->edges = n;
    }
    else {
        edge->target->edges = NULL;
    }

    edge->next = state->recycled;
    state->recycled = edge;
}

static Edge *newEdgePair(HullState *state, Vertex* from, Vertex* to)
{
    assert(from && to);
    Edge* e = state->recycled;
    Edge* r;
    if (e) {
        state->recycled = e->next;
        r = reverse_edge(e);
    } else {
        EdgePair *pair = take(state->arena, 1, sizeof(EdgePair), ALIGNMENT(EdgePair));
        if (!pair) {
            state->exhausted = true;
            return NULL;
        }
        e = &pair->sides[0];
        r = &pair->sides[1];
        e->reverse_offset = 1;
        r->reverse_offset = -1;
    }
    e->copy = state->mergeStamp;
    r->copy = state->mergeStamp;
    e->target = to;
    r->target = from;
    return e;
}

static bool mergeProjection(IntermediateHull *h0, IntermediateHull *h1, Vertex **left, Vertex **right)
{
    Vertex* v0 = h0->maxYx;
    Vertex* v1 = h1->minYx;
    if ((v0->point.x == v1->point.x) && (v0->point.y == v1->point.y)) {
        assert(v0->point.z < v1->point.z);
        Vertex* v1p = v1->prev;
        if (v1p == v1) {
            *left = v0;
            if (v1->edges) {
                assert(v1->edges->next == v1->edges);
                v1 = v1->edges->target;
                assert(v1->edges->next == v1->edges);
            }
            *right = v1;
            return false;
        }
        Vertex* v1n = v1->next;
        v1p->next = v1n;
        v1n->prev = v1p;
        if (v1 == h1->minXy) {
            if ((v1n->point.x < v1p->point.x) || ((v1n->point.x == v1p->point.x) && (v1n->point.y < v1p->point.y))) {
                h1->minXy = v1n;
            }
            else {
                h1->minXy = v1p;
            }
        }
        if (v1 == h1->maxXy) {
            if ((v1n->point.x > v1p->point.x) || ((v1n->point.x == v1p->point.x) && (v1n->point.y > v1p->point.y))) {
                h1->maxXy = v1n;
            }
            else {
                h1->maxXy = v1p;
            }
        }
    }

    v0 = h0->maxXy;
    v1 = h1->maxXy;
    Vertex* v00 = NULL;
    Vertex* v10 = NULL;
    int32_t sign = 1;

    for (int32_t side = 0; side <= 1; side++) {
        int32_t dx = (v1->point.x - v0->point.x) * sign;
        if (dx > 0) {
            while (true) {
                int32_t dy = v1->point.y - v0->point.y;

                Vertex* w0 = side ? v0->next : v0->prev;
                if (w0 != v0) {
                    int32_t dx0 = (w0->point.x - v0->point.x) * sign;
                    int32_t dy0 = w0->point.y - v0->point.y;
                    if ((dy0 <= 0) && ((dx0 == 0) || ((dx0 < 0) && (dy0 * dx <= dy * dx0)))) {
                        v0 = w0;
                        dx = (v1->point.x - v0->point.x) * sign;
                        continue;
                    }
                }

                Vertex* w1 = side ? v1->next : v1->prev;
                if (w1 != v1) {
                    int32_t dx1 = (w1->point.x - v1->point.x) * sign;
                    int32_t dy1 = w1->point.y - v1->point.y;
                    int32_t dxn = (w1->point.x - v0->point.x) * sign;
                    if ((dxn > 0) && (dy1 < 0) && ((dx1 == 0) || ((dx1 < 0) && (dy1 * dx < dy * dx1)))) {
                        v1 = w1;
                        dx = dxn;
                        continue;
                    }
                }

                break;
            }
        }
        else if (dx < 0) {
            while (true) {
                int32_t dy = v1->point.y - v0->point.y;

                Vertex* w1 = side ? v1->prev : v1->next;
                if (w1 != v1) {
                    int32_t dx1 = (w1->point.x - v1->point.x) * sign;
                    int32_t dy1 = w1->point.y - v1->point.y;
                    if ((dy1 >= 0) && ((dx1 == 0) || ((dx1 < 0) && (dy1 * dx <= dy * dx1)))) {
                        v1 = w1;
                        dx = (v1->point.x - v0->point.x) * sign;
                        continue;
                    }
                }

                Vertex* w0 = side ? v0->prev : v0->next;
                if (w0 != v0) {
                    int32_t dx0 = (w0->point.x - v0->point.x) * sign;
                    int32_t dy0 = w0->point.y - v0->point.y;
                    int32_t dxn = (v1->point.x - w0->point.x) * sign;
                    if ((dxn < 0) && (dy0 > 0) && ((dx0 == 0) || ((dx0 < 0) && (dy0 * dx < dy * dx0)))) {
                        v0 = w0;
                        dx = dxn;
                        continue;
                    }
                }

                break;
            }
        }
        else {
            int32_t x = v0->point.x;
            int32_t y0 = v0->point.y;
            Vertex* w0 = v0;
            Vertex* t;
            while (((t = side ? w0->next : w0->prev) != v0) && (t->point.x == x) && (t->point.y <= y0)) {
                w0 = t;
                y0 = t->point.y;
            }
            v0 = w0;

            int32_t y1 = v1->point.y;
            Vertex* w1 = v1;
            while (((t = side ? w1->prev : w1->next) != v1) && (t->point.x == x) && (t->point.y >= y1)) {
                w1 = t;
                y1 = t->point.y;
            }
            v1 = w1;
        }

        if (side == 0) {
            v00 = v0;
            v10 = v1;

            v0 = h0->minXy;
            v1 = h1->minXy;
            sign = -1;
        }
    }

    v0->prev = v1;
    v1->next = v0;

    v00->next = v10;
    v10->prev = v00;

    if (h1->minXy->point.x < h0->minXy->point.x) {
        h0->minXy = h1->minXy;
    }
    if (h1->maxXy->point.x >= h0->maxXy->point.x) {
        h0->maxXy = h1->maxXy;
    }

    h0->maxYx = h1->maxYx;

    *left = v00;
    *right = v10;

    return true;
}

static void computeInternal(HullState *state, int32_t start, int32_t end, IntermediateHull *result)
{
    int32_t n = end - start;
    switch (n) {
    case 0:
        result->minXy = NULL;
        result->maxXy = NULL;
        result->minYx = NULL;
        result->maxYx = NULL;
        return;
    case 2: {
        Vertex* v = &state->originalVertices[start];
        Vertex* w = v + 1;
        if (!point_equal(v->point, w->point)) {
            int32_t dx = v->point.x - w->point.x;
            int32_t dy = v->point.y - w->point.y;

            if ((dx == 0) && (dy == 0)) {
                if (v->point.z > w->point.z) {
                    Vertex* t = w;
                    w = v;
                    v = t;
                }
                assert(v->point.z < w->point.z);
                v->next = v;
                v->prev = v;
                result->minXy = v;
                result->maxXy = v;
                result->minYx = v;
                result->maxYx = v;
            }
            else {
                v->next = w;
                v->prev = w;
                w->next = v;
                w->prev = v;

                if ((dx < 0) || ((dx == 0) && (dy < 0))) {
                    result->minXy = v;
                    result->maxXy = w;
                }
                else {
                    result->minXy = w;
                    result->maxXy = v;
                }

                if ((dy < 0) || ((dy == 0) && (dx < 0))) {
                    result->minYx = v;
                    result->maxYx = w;
                }
                else {
                    result->minYx = w;
                    result->maxYx = v;
                }
            }

            Edge* e = newEdgePair(state, v, w);
            if (!e) return;
            link(e, e);
            v->edges = e;

            e = reverse_edge(e);
            link(e, e);
            w->edges = e;

            return;
        }
    }
    // lint -fallthrough
    case 1: {
        Vertex* v = &state->originalVertices[start];
        v->edges = NULL;
        v->next = v;
        v->prev = v;

        result->minXy = v;
        result->maxXy = v;
        result->minYx = v;
        result->maxYx = v;

        return;
    }
    }

    // Both children have at most ceil(n/2) points. The input limit bounds
    // this divide-and-conquer stack to 29 active frames.
    int32_t split0 = start + n / 2;
    Point32 p = state->originalVertices[split0 - 1].point;
    int32_t split1 = split0;
    while ((split1 < end) && (point_equal(state->originalVertices[split1].point, p))) {
        split1++;
    }
    computeInternal(state, start, split0, result);
    if (state->exhausted) return;
    IntermediateHull hull1;
    computeInternal(state, split1, end, &hull1);
    if (state->exhausted) return;
    merge(state, result, &hull1);
}


static Orientation getOrientation(const Edge* prev, const Edge* next, Point32 s, Point32 t)
{
    const Vertex *source = reverse_const_edge(next)->target;
    assert(reverse_const_edge(prev)->target == source);
    if (prev->next == next) {
        if (prev->prev == next) {
            Point64 n = cross32(t, s);
            Point64 m = cross32(point_sub(prev->target->point, source->point), point_sub(next->target->point, source->point));
            assert(!point_zero(m));
            int64_t dot = dot64(n, m);
            assert(dot != 0);
            return (dot > 0) ? COUNTER_CLOCKWISE : CLOCKWISE;
        }
        return COUNTER_CLOCKWISE;
    }
    else if (prev->prev == next) {
        return CLOCKWISE;
    }
    else {
        return NONE;
    }
}

static Edge *findMaxAngle(HullState *state, bool ccw, const Vertex* start, Point32 s, Point64 rxs, Point64 sxrxs, Rational64 *minCot)
{
    Edge* minEdge = NULL;

    Edge* e = start->edges;
    if (e) {
        do {
            if (e->copy > state->mergeStamp) {
                Point32 t = point_sub(e->target->point, start->point);
                Rational64 cot = rational(dot_mixed(t, sxrxs), dot_mixed(t, rxs));
                if (is_nan(cot)) {
                    assert(ccw ? (dot32(t, s) < 0) : (dot32(t, s) > 0));
                }
                else {
                    int32_t cmp;
                    if (minEdge == NULL) {
                        *minCot = cot;
                        minEdge = e;
                    }
                    else if ((cmp = compare_rational(cot, *minCot)) < 0) {
                        *minCot = cot;
                        minEdge = e;
                    }
                    else if ((cmp == 0) && (ccw == (getOrientation(minEdge, e, s, t) == COUNTER_CLOCKWISE))) {
                        minEdge = e;
                    }
                }
            }
            e = e->next;
        } while (e != start->edges);
    }
    return minEdge;
}

static void findEdgeForCoplanarFaces(HullState *state, Vertex* c0, Vertex* c1, Edge **edge0, Edge **edge1, Vertex* stop0, Vertex* stop1)
{
    Edge* start0 = (*edge0);
    Edge* start1 = (*edge1);
    Point32 et0 = start0 ? start0->target->point : c0->point;
    Point32 et1 = start1 ? start1->target->point : c1->point;
    Point32 s = point_sub(c1->point, c0->point);
    Point64 normal = cross32(point_sub((start0 ? start0 : start1)->target->point, c0->point), s);
    int64_t dist = dot_mixed(c0->point, normal);
    assert(!start1 || (dot_mixed(start1->target->point, normal) == dist));
    Point64 perp = cross_mixed(s, normal);
    assert(!point_zero(perp));


    int64_t maxDot0 = dot_mixed(et0, perp);
    if ((*edge0)) {
        while ((*edge0)->target != stop0) {
            Edge* e = reverse_edge((*edge0))->prev;
            if (dot_mixed(e->target->point, normal) < dist) {
                break;
            }
            assert(dot_mixed(e->target->point, normal) == dist);
            if (e->copy == state->mergeStamp) {
                break;
            }
            int64_t dot = dot_mixed(e->target->point, perp);
            if (dot <= maxDot0) {
                break;
            }
            maxDot0 = dot;
            (*edge0) = e;
            et0 = e->target->point;
        }
    }

    int64_t maxDot1 = dot_mixed(et1, perp);
    if ((*edge1)) {
        while ((*edge1)->target != stop1) {
            Edge* e = reverse_edge((*edge1))->next;
            if (dot_mixed(e->target->point, normal) < dist) {
                break;
            }
            assert(dot_mixed(e->target->point, normal) == dist);
            if (e->copy == state->mergeStamp) {
                break;
            }
            int64_t dot = dot_mixed(e->target->point, perp);
            if (dot <= maxDot1) {
                break;
            }
            maxDot1 = dot;
            (*edge1) = e;
            et1 = e->target->point;
        }
    }


    int64_t dx = maxDot1 - maxDot0;
    if (dx > 0) {
        while (true) {
            int64_t dy = dot32(point_sub(et1, et0), s);

            if ((*edge0) && ((*edge0)->target != stop0)) {
                Edge* f0 = reverse_edge((*edge0)->next);
                if (f0->copy > state->mergeStamp) {
                    int64_t dx0 = dot_mixed(point_sub(f0->target->point, et0), perp);
                    int64_t dy0 = dot32(point_sub(f0->target->point, et0), s);
                    if ((dx0 == 0) ? (dy0 < 0) : ((dx0 < 0) && (compare_rational(rational(dy0, dx0), rational(dy, dx)) >= 0))) {
                        et0 = f0->target->point;
                        dx = dot_mixed(point_sub(et1, et0), perp);
                        (*edge0) = ((*edge0) == start0) ? NULL : f0;
                        continue;
                    }
                }
            }

            if ((*edge1) && ((*edge1)->target != stop1)) {
                Edge* f1 = reverse_edge((*edge1))->next;
                if (f1->copy > state->mergeStamp) {
                    Point32 d1 = point_sub(f1->target->point, et1);
                    if (dot_mixed(d1, normal) == 0) {
                        int64_t dx1 = dot_mixed(d1, perp);
                        int64_t dy1 = dot32(d1, s);
                        int64_t dxn = dot_mixed(point_sub(f1->target->point, et0), perp);
                        if ((dxn > 0) && ((dx1 == 0) ? (dy1 < 0) : ((dx1 < 0) && (compare_rational(rational(dy1, dx1), rational(dy, dx)) > 0)))) {
                            (*edge1) = f1;
                            et1 = (*edge1)->target->point;
                            dx = dxn;
                            continue;
                        }
                    }
                    else {
                        assert(((*edge1) == start1) && (dot_mixed(d1, normal) < 0));
                    }
                }
            }

            break;
        }
    }
    else if (dx < 0) {
        while (true) {
            int64_t dy = dot32(point_sub(et1, et0), s);

            if ((*edge1) && ((*edge1)->target != stop1)) {
                Edge* f1 = reverse_edge((*edge1)->prev);
                if (f1->copy > state->mergeStamp) {
                    int64_t dx1 = dot_mixed(point_sub(f1->target->point, et1), perp);
                    int64_t dy1 = dot32(point_sub(f1->target->point, et1), s);
                    if ((dx1 == 0) ? (dy1 > 0) : ((dx1 < 0) && (compare_rational(rational(dy1, dx1), rational(dy, dx)) <= 0))) {
                        et1 = f1->target->point;
                        dx = dot_mixed(point_sub(et1, et0), perp);
                        (*edge1) = ((*edge1) == start1) ? NULL : f1;
                        continue;
                    }
                }
            }

            if ((*edge0) && ((*edge0)->target != stop0)) {
                Edge* f0 = reverse_edge((*edge0))->prev;
                if (f0->copy > state->mergeStamp) {
                    Point32 d0 = point_sub(f0->target->point, et0);
                    if (dot_mixed(d0, normal) == 0) {
                        int64_t dx0 = dot_mixed(d0, perp);
                        int64_t dy0 = dot32(d0, s);
                        int64_t dxn = dot_mixed(point_sub(et1, f0->target->point), perp);
                        if ((dxn < 0) && ((dx0 == 0) ? (dy0 > 0) : ((dx0 < 0) && (compare_rational(rational(dy0, dx0), rational(dy, dx)) < 0)))) {
                            (*edge0) = f0;
                            et0 = (*edge0)->target->point;
                            dx = dxn;
                            continue;
                        }
                    }
                    else {
                        assert(((*edge0) == start0) && (dot_mixed(d0, normal) < 0));
                    }
                }
            }

            break;
        }
    }
}

static void merge(HullState *state, IntermediateHull *h0, IntermediateHull *h1)
{
    if (!h1->maxXy) {
        return;
    }
    if (!h0->maxXy) {
        h0 = h1;
        return;
    }

    state->mergeStamp--;

    Vertex* c0 = NULL;
    Edge* toPrev0 = NULL;
    Edge* firstNew0 = NULL;
    Edge* pendingHead0 = NULL;
    Edge* pendingTail0 = NULL;
    Vertex* c1 = NULL;
    Edge* toPrev1 = NULL;
    Edge* firstNew1 = NULL;
    Edge* pendingHead1 = NULL;
    Edge* pendingTail1 = NULL;
    Point32 prevPoint;

    if (mergeProjection(h0, h1, &c0, &c1)) {
        Point32 s = point_sub(c1->point, c0->point);
        Point64 normal = cross32((Point32){0, 0, -1}, s);
        Point64 t = cross_mixed(s, normal);
        assert(!point_zero(t));

        Edge* e = c0->edges;
        Edge* start0 = NULL;
        if (e) {
            do {
                int64_t dot = dot_mixed(point_sub(e->target->point, c0->point), normal);
                assert(dot <= 0);
                if ((dot == 0) && (dot_mixed(point_sub(e->target->point, c0->point), t) > 0)) {
                    if (!start0 || (getOrientation(start0, e, s, (Point32){0, 0, -1}) == CLOCKWISE)) {
                        start0 = e;
                    }
                }
                e = e->next;
            } while (e != c0->edges);
        }

        e = c1->edges;
        Edge* start1 = NULL;
        if (e) {
            do {
                int64_t dot = dot_mixed(point_sub(e->target->point, c1->point), normal);
                assert(dot <= 0);
                if ((dot == 0) && (dot_mixed(point_sub(e->target->point, c1->point), t) > 0)) {
                    if (!start1 || (getOrientation(start1, e, s, (Point32){0, 0, -1}) == COUNTER_CLOCKWISE)) {
                        start1 = e;
                    }
                }
                e = e->next;
            } while (e != c1->edges);
        }

        if (start0 || start1) {
            findEdgeForCoplanarFaces(state, c0, c1, &start0, &start1, NULL, NULL);
            if (start0) {
                c0 = start0->target;
            }
            if (start1) {
                c1 = start1->target;
            }
        }

        prevPoint = c1->point;
        prevPoint.z++;
    }
    else {
        prevPoint = c1->point;
        prevPoint.x++;
    }

    Vertex* first0 = c0;
    Vertex* first1 = c1;
    bool firstRun = true;

    while (true) {
        Point32 s = point_sub(c1->point, c0->point);
        Point32 r = point_sub(prevPoint, c0->point);
        Point64 rxs = cross32(r, s);
        Point64 sxrxs = cross_mixed(s, rxs);

        Rational64 minCot0 = rational(0, 0);
        Edge* min0 = findMaxAngle(state, false, c0, s, rxs, sxrxs, &minCot0);
        Rational64 minCot1 = rational(0, 0);
        Edge* min1 = findMaxAngle(state, true, c1, s, rxs, sxrxs, &minCot1);
        if (!min0 && !min1) {
            Edge* e = newEdgePair(state, c0, c1);
            if (!e) return;
            link(e, e);
            c0->edges = e;

            e = reverse_edge(e);
            link(e, e);
            c1->edges = e;
            return;
        }
        else {
            int32_t cmp = !min0 ? 1 : !min1 ? -1 : compare_rational(minCot0, minCot1);
            if (firstRun || ((cmp >= 0) ? !is_negative_infinity(minCot1) : !is_negative_infinity(minCot0))) {
                Edge* e = newEdgePair(state, c0, c1);
                if (!e) return;
                if (pendingTail0) {
                    pendingTail0->prev = e;
                }
                else {
                    pendingHead0 = e;
                }
                e->next = pendingTail0;
                pendingTail0 = e;

                e = reverse_edge(e);
                if (pendingTail1) {
                    pendingTail1->next = e;
                }
                else {
                    pendingHead1 = e;
                }
                e->prev = pendingTail1;
                pendingTail1 = e;
            }

            Edge* e0 = min0;
            Edge* e1 = min1;


            if (cmp == 0) {
                findEdgeForCoplanarFaces(state, c0, c1, &e0, &e1, NULL, NULL);
            }

            if ((cmp >= 0) && e1) {
                if (toPrev1) {
                    for (Edge *e = toPrev1->next, *n = NULL; e != min1; e = n) {
                        n = e->next;
                        removeEdgePair(state, e);
                    }
                }

                if (pendingTail1) {
                    if (toPrev1) {
                        link(toPrev1, pendingHead1);
                    }
                    else {
                        link(min1->prev, pendingHead1);
                        firstNew1 = pendingHead1;
                    }
                    link(pendingTail1, min1);
                    pendingHead1 = NULL;
                    pendingTail1 = NULL;
                }
                else if (!toPrev1) {
                    firstNew1 = min1;
                }

                prevPoint = c1->point;
                c1 = e1->target;
                toPrev1 = reverse_edge(e1);
            }

            if ((cmp <= 0) && e0) {
                if (toPrev0) {
                    for (Edge *e = toPrev0->prev, *n = NULL; e != min0; e = n) {
                        n = e->prev;
                        removeEdgePair(state, e);
                    }
                }

                if (pendingTail0) {
                    if (toPrev0) {
                        link(pendingHead0, toPrev0);
                    }
                    else {
                        link(pendingHead0, min0->next);
                        firstNew0 = pendingHead0;
                    }
                    link(min0, pendingTail0);
                    pendingHead0 = NULL;
                    pendingTail0 = NULL;
                }
                else if (!toPrev0) {
                    firstNew0 = min0;
                }

                prevPoint = c0->point;
                c0 = e0->target;
                toPrev0 = reverse_edge(e0);
            }
        }

        if ((c0 == first0) && (c1 == first1)) {
            if (toPrev0 == NULL) {
                link(pendingHead0, pendingTail0);
                c0->edges = pendingTail0;
            }
            else {
                for (Edge *e = toPrev0->prev, *n = NULL; e != firstNew0; e = n) {
                    n = e->prev;
                    removeEdgePair(state, e);
                }
                if (pendingTail0) {
                    link(pendingHead0, toPrev0);
                    link(firstNew0, pendingTail0);
                }
            }

            if (toPrev1 == NULL) {
                link(pendingTail1, pendingHead1);
                c1->edges = pendingTail1;
            }
            else {
                for (Edge *e = toPrev1->next, *n = NULL; e != firstNew1; e = n) {
                    n = e->next;
                    removeEdgePair(state, e);
                }
                if (pendingTail1) {
                    link(toPrev1, pendingHead1);
                    link(pendingTail1, firstNew1);
                }
            }

            return;
        }

        firstRun = false;
    }
}

static bool point_less(Point32 p, Point32 q)
{
    if (p.y != q.y) return p.y < q.y;
    if (p.x != q.x) return p.x < q.x;
    return p.z < q.z;
}

static void sift_points(Point32 *points, size_t count, size_t root)
{
    while (root < count / 2) {
        size_t child = 2 * root + 1;
        if (child + 1 < count && point_less(points[child], points[child + 1])) ++child;
        if (!point_less(points[root], points[child])) return;
        const Point32 saved = points[root];
        points[root] = points[child];
        points[child] = saved;
        root = child;
    }
}

static void sort_points(Point32 *points, size_t count, unsigned budget)
{
    // Equal keys have no source ID or other payload. Recurse on the smaller
    // partition only. A heap pass bounds worst-case work without extra space.
    while (count > 16) {
        if (budget == 0) {
            for (size_t i = count / 2; i != 0; --i) sift_points(points, count, i - 1);
            for (size_t i = count - 1; i != 0; --i) {
                const Point32 saved = points[0];
                points[0] = points[i];
                points[i] = saved;
                sift_points(points, i, 0);
            }
            return;
        }
        --budget;
        const Point32 pivot = points[(count - 1) / 2];
        ptrdiff_t a = -1, b = (ptrdiff_t)(count);
        for (;;) {
            do { ++a; } while (point_less(points[a], pivot));
            do { --b; } while (point_less(pivot, points[b]));
            if (a >= b) break;
            const Point32 saved = points[a];
            points[a] = points[b];
            points[b] = saved;
        }
        const size_t left = (size_t)(b + 1);
        assert(left > 0 && left < count);
        const size_t right = count - left;
        if (left < right) {
            sort_points(points, left, budget);
            points += left;
            count = right;
        } else {
            sort_points(points + left, right, budget);
            count = left;
        }
    }
    for (size_t i = 1; i < count; ++i) {
        const Point32 value = points[i];
        size_t j = i;
        while (j && point_less(value, points[j - 1])) {
            points[j] = points[j - 1];
            --j;
        }
        points[j] = value;
    }
}

static deps_status compute(HullState *state, deps_rows vertices)
{
    Float3 min = {1e30f, 1e30f, 1e30f}, max = {-1e30f, -1e30f, -1e30f};
    const size_t count = vertices.count;
    for (size_t i = 0; i < count; ++i) {
        const double *xyz = (const double *)((const unsigned char *)vertices.data + i * vertices.stride);
        for (int axis = 0; axis < 3; ++axis) {
            const float p = (float)(xyz[axis]);
            if (p < min[axis]) min[axis] = p;
            if (max[axis] < p) max[axis] = p;
        }
    }
    Float3 s;
    for (int axis = 0; axis < 3; ++axis) s[axis] = max[axis] - min[axis];
    // Preserve Bullet's axis ties and multiply by the rounded reciprocal.
    Grid *grid = state->grid;
    grid->maxAxis = s[0] < s[1] ? (s[1] < s[2] ? 2 : 1) : (s[0] < s[2] ? 2 : 0);
    grid->minAxis = s[0] < s[1] ? (s[0] < s[2] ? 0 : 2) : (s[1] < s[2] ? 1 : 2);
    if (grid->minAxis == grid->maxAxis) grid->minAxis = (grid->maxAxis + 1) % 3;
    grid->medAxis = 3 - grid->maxAxis - grid->minAxis;
    for (int axis = 0; axis < 3; ++axis) {
        s[axis] *= (1.0f / 10216.0f);
        if ((grid->medAxis + 1) % 3 != grid->maxAxis) s[axis] *= -1;
        grid->scaling[axis] = s[axis];
        if (s[axis] != 0) s[axis] = 1.0f / s[axis];
        grid->center[axis] = (min[axis] + max[axis]) * 0.5f;
    }

    state->originalVertices = take(state->arena, count, sizeof(Vertex), ALIGNMENT(Vertex));
    if (!state->originalVertices) return DEPS_OUT_OF_MEMORY;
    const size_t mark = state->arena->used;
    Point32 *points = take(state->arena, count, sizeof(Point32), ALIGNMENT(Point32));
    if (!points) return DEPS_OUT_OF_MEMORY;
    for (size_t i = 0; i < count; i++) {
        const double *xyz = (const double *)((const unsigned char *)vertices.data + i * vertices.stride);
        Float3 p;
        for (int axis = 0; axis < 3; ++axis) {
            p[axis] = ((float)(xyz[axis]) - grid->center[axis]) * s[axis];
            if (!(p[axis] >= -10216 && p[axis] <= 10216)) return DEPS_ERROR;
        }
        points[i] = (Point32){(int32_t)p[grid->medAxis], (int32_t)p[grid->maxAxis], (int32_t)p[grid->minAxis]};
    }
    unsigned budget = 0;
    for (size_t n = count; n; n >>= 1) budget += 2;
    sort_points(points, count, budget);
    for (size_t i = 0; i < count; i++) {
        state->originalVertices[i] = (Vertex){.point = points[i], .copy = -1};
    }
    state->arena->used = mark;

    state->mergeStamp = -3;

    IntermediateHull hull;
    computeInternal(state, 0, (int32_t)count, &hull);
    if (state->exhausted) return DEPS_OUT_OF_MEMORY;
    state->vertexList = hull.minXy;
    return DEPS_OK;
}

static void get_coordinates(const Grid *grid, Point32 point, Float3 p)
{
    p[grid->medAxis] = (float)point.x;
    p[grid->maxAxis] = (float)point.y;
    p[grid->minAxis] = (float)point.z;
    // Two rounded operations, as in the original vector multiply then add.
    for (int axis = 0; axis < 3; ++axis) p[axis] *= grid->scaling[axis];
    for (int axis = 0; axis < 3; ++axis) p[axis] += grid->center[axis];
}

typedef union HullAlign { PreparedHull hull; Vertex vertex; EdgePair pair; Point32 point; } HullAlign;
ALIGN_TAG(HullAlign);
static const size_t scratch_alignment = ALIGNMENT(HullAlign);

static bool aligned_scratch(const void *scratch, size_t bytes)
{
    return bytes <= PTRDIFF_MAX && (uintptr_t)scratch % scratch_alignment == 0;
}

static bool valid_output(const deps_output *output, size_t width, size_t alignment)
{
    return output && output->size <= output->capacity && output->capacity <= PTRDIFF_MAX / width &&
        (!output->capacity || (output->data && (uintptr_t)output->data % alignment == 0));
}

/* With no output, mark the visited face and count its non-wrapping fan.
   Emission follows only reverse/prev links and does not change face marks. */
static void walk_fan(Edge *start, size_t *count, unsigned char *output)
{
    const int a = reverse_edge(start)->target->copy;
    int b = start->target->copy;
    bool fan_open = true;
    if (!output) start->copy = 0;
    for (Edge *edge = reverse_edge(start)->prev; edge != start; edge = reverse_edge(edge)->prev) {
        const int c = edge->target->copy;
        if (c == a) fan_open = false;
        if (fan_open) {
            if (output) {
                const int row[3] = {a, b, c};
                memcpy(output + sizeof(row) * *count, row, sizeof(row));
            }
            ++*count;
        }
        b = c;
        if (!output) edge->copy = 0;
    }
}

static void prepare_faces(PreparedHull *hull)
{
    Edge **tail = &hull->faces;
    for (Vertex *v = hull->head; v; v = v->next) {
        Edge *first = v->edges;
        if (!first) continue;
        Edge *edge = first;
        do {
            Edge *next = edge->next;
            if (edge->copy < 0) {
                const size_t before = hull->counts.triangles;
                walk_fan(edge, &hull->counts.triangles, NULL);
                if (hull->counts.triangles != before) {
                    // Keep ordered face starts in links already read above.
                    *tail = edge;
                    tail = &edge->next;
                }
            }
            edge = next;
        } while (edge != first);
    }
    *tail = NULL;
}

static Vertex **visit_vertex(PreparedHull *hull, Vertex **tail, Vertex *v)
{
    if (v->copy >= 0) return tail;
    v->copy = (int32_t)hull->counts.points++;
    v->next = NULL;
    *tail = v;
    return &v->next;
}

size_t deps_local_hull_scratch_alignment(void) { return scratch_alignment; }

deps_status deps_local_hull_prepare(deps_rows xyz, void *scratch, size_t scratch_bytes,
                                    deps_hull_counts *counts, size_t *scratch_used)
{
    if (!counts || !xyz.count || !xyz.data || xyz.count > INT32_MAX / 6 || xyz.stride < sizeof(double) * 3 ||
        xyz.stride % ALIGNMENT(double) || xyz.count > PTRDIFF_MAX / xyz.stride ||
        (uintptr_t)xyz.data % ALIGNMENT(double)) return DEPS_ERROR;
    if (!scratch || !scratch_bytes) return DEPS_OUT_OF_MEMORY;
    if (!aligned_scratch(scratch, scratch_bytes)) return DEPS_ERROR;

    Arena arena = {scratch, scratch_bytes, 0, 0};
    PreparedHull *prepared = take(&arena, 1, sizeof(PreparedHull), ALIGNMENT(PreparedHull));
    if (!prepared) return DEPS_OUT_OF_MEMORY;
    *prepared = (PreparedHull){0};
    HullState hull = {.arena = &arena, .grid = &prepared->grid};
    const deps_status status = compute(&hull, xyz);
    if (status != DEPS_OK) return status;
    // Reuse the dead projection links for first-discovery output order.
    Vertex **tail = visit_vertex(prepared, &prepared->head, hull.vertexList);
    for (Vertex *v = prepared->head; v; v = v->next) {
        Edge *first = v->edges;
        if (!first) continue;
        Edge *e = first;
        do {
            tail = visit_vertex(prepared, tail, e->target);
            e = e->next;
        } while (e != first);
    }
    prepare_faces(prepared);
    prepared->bytes_used = arena.peak;
    *counts = prepared->counts;
    if (scratch_used) *scratch_used = arena.peak;
    return DEPS_OK;
}

deps_status deps_local_hull_emit(void *scratch, size_t scratch_bytes, deps_output *points, deps_output *triangles)
{
    if (points == triangles || !valid_output(points, 3 * sizeof(double), ALIGNMENT(double)) ||
        !valid_output(triangles, 3 * sizeof(int), ALIGNMENT(int)) || !aligned_scratch(scratch, scratch_bytes))
        return DEPS_ERROR;
    if (!scratch || scratch_bytes < sizeof(PreparedHull)) return DEPS_OUT_OF_MEMORY;
    PreparedHull *hull = scratch;
    if (!hull->head) return DEPS_ERROR;
    if (scratch_bytes < hull->bytes_used || hull->counts.points > points->capacity - points->size ||
        hull->counts.triangles > triangles->capacity - triangles->size) return DEPS_OUT_OF_MEMORY;

    unsigned char *coords = (unsigned char *)points->data + 3 * sizeof(double) * points->size;
    for (const Vertex *v = hull->head; v; v = v->next) {
        Float3 p;
        get_coordinates(&hull->grid, v->point, p);
        const double row[3] = {p[0], p[1], p[2]};
        memcpy(coords, row, sizeof(row));
        coords += sizeof(row);
    }
    for (Edge *face = hull->faces; face; face = face->next)
        walk_fan(face, &triangles->size, triangles->data);
    points->size += hull->counts.points;
    hull->head = NULL;
    return DEPS_OK;
}

deps_status deps_local_hull(deps_rows xyz, void *scratch, size_t scratch_bytes,
                           deps_output *points, deps_output *triangles, size_t *scratch_used)
{
    if (points == triangles || !valid_output(points, 3 * sizeof(double), ALIGNMENT(double)) ||
        !valid_output(triangles, 3 * sizeof(int), ALIGNMENT(int))) return DEPS_ERROR;
    size_t used = 0;
    if (xyz.count) {
        deps_hull_counts counts;
        deps_status status = deps_local_hull_prepare(xyz, scratch, scratch_bytes, &counts, &used);
        if (status != DEPS_OK) return status;
        status = deps_local_hull_emit(scratch, scratch_bytes, points, triangles);
        if (status != DEPS_OK) return status;
    }
    if (scratch_used) *scratch_used = used;
    return DEPS_OK;
}
