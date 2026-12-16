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
#include "deps_buffers.h"

#include <algorithm>
#include <bit>
#include <cassert>
#include <cstddef>
#include <cstdint>
#include <new>

namespace {
struct Arena {
    unsigned char *data;
    size_t capacity;
    size_t used = 0;
    size_t peak = 0;
};

template<class T> T *take(Arena &arena, size_t count)
{
    const size_t pad = (alignof(T) - arena.used % alignof(T)) % alignof(T);
    const size_t available = arena.capacity - arena.used;
    if (pad > available || count > (available - pad) / sizeof(T)) return nullptr;
    auto *result = reinterpret_cast<T *>(arena.data + arena.used + pad);
    arena.used += pad + count * sizeof(T);
    arena.peak = std::max(arena.used, arena.peak);
    return result;
}

// Convex hull implementation based on Preparata and Hong
// Ole Kniemeyer, MAXON Computer GmbH
using Float3 = std::array<float, 3>;

struct Point64 {
    int64_t x;
    int64_t y;
    int64_t z;

    Point64(int64_t x, int64_t y, int64_t z)
        : x(x)
        , y(y)
        , z(z)
    {
    }

    bool isZero()
    {
        return (x == 0) && (y == 0) && (z == 0);
    }

    int64_t dot(const Point64& b) const
    {
        return x * b.x + y * b.y + z * b.z;
    }
};

struct Point32 {
    int32_t x;
    int32_t y;
    int32_t z;

    Point32()
    {
    }

    Point32(int32_t x, int32_t y, int32_t z)
        : x(x)
        , y(y)
        , z(z)
    {
    }

    bool operator==(const Point32& b) const
    {
        return (x == b.x) && (y == b.y) && (z == b.z);
    }

    Point64 cross(const Point32& b) const
    {
        return Point64(y * b.z - z * b.y, z * b.x - x * b.z, x * b.y - y * b.x);
    }

    Point64 cross(const Point64& b) const
    {
        return Point64(y * b.z - z * b.y, z * b.x - x * b.z, x * b.y - y * b.x);
    }

    int64_t dot(const Point32& b) const
    {
        return x * b.x + y * b.y + z * b.z;
    }

    int64_t dot(const Point64& b) const
    {
        return x * b.x + y * b.y + z * b.z;
    }

    Point32 operator-(const Point32& b) const
    {
        return Point32(x - b.x, y - b.y, z - b.z);
    }
};

struct WideProduct { uint64_t high, low; };

WideProduct multiply_wide(uint64_t a, uint64_t b)
{
#if defined(__SIZEOF_INT128__)
    const auto product = static_cast<__uint128_t>(a) * b;
    return {static_cast<uint64_t>(product >> 64), static_cast<uint64_t>(product)};
#else
    const uint64_t al = static_cast<uint32_t>(a), ah = a >> 32;
    const uint64_t bl = static_cast<uint32_t>(b), bh = b >> 32;
    const uint64_t p00 = al * bl, p01 = al * bh, p10 = ah * bl;
    const uint64_t middle = (p00 >> 32) + static_cast<uint32_t>(p01) + static_cast<uint32_t>(p10);
    return {ah * bh + (p01 >> 32) + (p10 >> 32) + (middle >> 32),
            (middle << 32) | static_cast<uint32_t>(p00)};
#endif
}

struct Rational64 {
    uint64_t numerator, denominator;
    int32_t sign;

    Rational64(int64_t num, int64_t den)
        : numerator(num < 0 ? uint64_t(0) - uint64_t(num) : uint64_t(num)),
          denominator(den < 0 ? uint64_t(0) - uint64_t(den) : uint64_t(den)),
          sign(((num > 0) - (num < 0)) * (den < 0 ? -1 : 1)) {}

    bool isNegativeInfinity() const { return sign < 0 && denominator == 0; }
    bool isNaN() const { return sign == 0 && denominator == 0; }

    int32_t compare(const Rational64 &b) const
    {
        if (sign != b.sign) return sign - b.sign;
        if (sign == 0) return 0;
        const auto lhs = multiply_wide(numerator, b.denominator);
        const auto rhs = multiply_wide(denominator, b.numerator);
        return sign * (lhs.high == rhs.high ? (lhs.low > rhs.low) - (lhs.low < rhs.low)
                                          : (lhs.high > rhs.high) - (lhs.high < rhs.high));
    }
};

struct Edge;

struct Vertex {
    Vertex* next = nullptr;
    Vertex* prev = nullptr;
    Edge* edges = nullptr;
    Point32 point;
    int32_t copy = -1;
};

Point32 operator-(const Vertex &a, const Vertex &b)
{
    return a.point - b.point;
}

struct Edge {
    Edge* next;
    Edge* prev;
    Vertex* target;
    int32_t copy;
    int32_t reverse_offset;
};

struct EdgePair {
    Edge sides[2];
};

Edge *reverse_edge(Edge *edge) { return edge + edge->reverse_offset; }
const Edge *reverse_edge(const Edge *edge) { return edge + edge->reverse_offset; }

void link(Edge *edge, Edge *next)
{
    assert(reverse_edge(edge)->target == reverse_edge(next)->target);
    edge->next = next;
    next->prev = edge;
}

struct IntermediateHull {
    Vertex* minXy = nullptr;
    Vertex* maxXy = nullptr;
    Vertex* minYx = nullptr;
    Vertex* maxYx = nullptr;
};

enum Orientation { NONE,
    CLOCKWISE,
    COUNTER_CLOCKWISE };

struct Grid {
    Float3 scaling, center;
    int32_t minAxis, medAxis, maxAxis;
};

struct HullState {
    Arena &arena;
    Grid &grid;
    Vertex *originalVertices = nullptr;
    Edge *recycled = nullptr;
    bool exhausted = false;
    int32_t mergeStamp;
    Vertex *vertexList = nullptr;
};

struct PreparedHull {
    Grid grid;
    Vertex *head;
    Edge *faces;
    deps_hull_counts counts;
    size_t bytes_used;
};

void merge(HullState &state, IntermediateHull& h0, IntermediateHull& h1);

void removeEdgePair(HullState &state, Edge* edge)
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

    edge->next = state.recycled;
    state.recycled = edge;
}

Edge* newEdgePair(HullState &state, Vertex* from, Vertex* to)
{
    assert(from && to);
    Edge* e = state.recycled;
    Edge* r;
    if (e) {
        state.recycled = e->next;
        r = reverse_edge(e);
    } else {
        auto *storage = take<EdgePair>(state.arena, 1);
        if (!storage) {
            state.exhausted = true;
            return nullptr;
        }
        auto *pair = new (storage) EdgePair;
        e = &pair->sides[0];
        r = &pair->sides[1];
        e->reverse_offset = 1;
        r->reverse_offset = -1;
    }
    e->copy = state.mergeStamp;
    r->copy = state.mergeStamp;
    e->target = to;
    r->target = from;
    return e;
}

bool mergeProjection(IntermediateHull& h0, IntermediateHull& h1, Vertex*& c0, Vertex*& c1)
{
    Vertex* v0 = h0.maxYx;
    Vertex* v1 = h1.minYx;
    if ((v0->point.x == v1->point.x) && (v0->point.y == v1->point.y)) {
        assert(v0->point.z < v1->point.z);
        Vertex* v1p = v1->prev;
        if (v1p == v1) {
            c0 = v0;
            if (v1->edges) {
                assert(v1->edges->next == v1->edges);
                v1 = v1->edges->target;
                assert(v1->edges->next == v1->edges);
            }
            c1 = v1;
            return false;
        }
        Vertex* v1n = v1->next;
        v1p->next = v1n;
        v1n->prev = v1p;
        if (v1 == h1.minXy) {
            if ((v1n->point.x < v1p->point.x) || ((v1n->point.x == v1p->point.x) && (v1n->point.y < v1p->point.y))) {
                h1.minXy = v1n;
            }
            else {
                h1.minXy = v1p;
            }
        }
        if (v1 == h1.maxXy) {
            if ((v1n->point.x > v1p->point.x) || ((v1n->point.x == v1p->point.x) && (v1n->point.y > v1p->point.y))) {
                h1.maxXy = v1n;
            }
            else {
                h1.maxXy = v1p;
            }
        }
    }

    v0 = h0.maxXy;
    v1 = h1.maxXy;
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

            v0 = h0.minXy;
            v1 = h1.minXy;
            sign = -1;
        }
    }

    v0->prev = v1;
    v1->next = v0;

    v00->next = v10;
    v10->prev = v00;

    if (h1.minXy->point.x < h0.minXy->point.x) {
        h0.minXy = h1.minXy;
    }
    if (h1.maxXy->point.x >= h0.maxXy->point.x) {
        h0.maxXy = h1.maxXy;
    }

    h0.maxYx = h1.maxYx;

    c0 = v00;
    c1 = v10;

    return true;
}

void computeInternal(HullState &state, int32_t start, int32_t end, IntermediateHull& result)
{
    int32_t n = end - start;
    switch (n) {
    case 0:
        result.minXy = NULL;
        result.maxXy = NULL;
        result.minYx = NULL;
        result.maxYx = NULL;
        return;
    case 2: {
        Vertex* v = &state.originalVertices[start];
        Vertex* w = v + 1;
        if (v->point != w->point) {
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
                result.minXy = v;
                result.maxXy = v;
                result.minYx = v;
                result.maxYx = v;
            }
            else {
                v->next = w;
                v->prev = w;
                w->next = v;
                w->prev = v;

                if ((dx < 0) || ((dx == 0) && (dy < 0))) {
                    result.minXy = v;
                    result.maxXy = w;
                }
                else {
                    result.minXy = w;
                    result.maxXy = v;
                }

                if ((dy < 0) || ((dy == 0) && (dx < 0))) {
                    result.minYx = v;
                    result.maxYx = w;
                }
                else {
                    result.minYx = w;
                    result.maxYx = v;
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
        Vertex* v = &state.originalVertices[start];
        v->edges = NULL;
        v->next = v;
        v->prev = v;

        result.minXy = v;
        result.maxXy = v;
        result.minYx = v;
        result.maxYx = v;

        return;
    }
    }

    // Both children have at most ceil(n/2) points. The input limit bounds
    // this divide-and-conquer stack to 29 active frames.
    int32_t split0 = start + n / 2;
    Point32 p = state.originalVertices[split0 - 1].point;
    int32_t split1 = split0;
    while ((split1 < end) && (state.originalVertices[split1].point == p)) {
        split1++;
    }
    computeInternal(state, start, split0, result);
    if (state.exhausted) return;
    IntermediateHull hull1;
    computeInternal(state, split1, end, hull1);
    if (state.exhausted) return;
    merge(state, result, hull1);
}


Orientation getOrientation(const Edge* prev, const Edge* next, const Point32& s, const Point32& t)
{
    const Vertex *source = reverse_edge(next)->target;
    assert(reverse_edge(prev)->target == source);
    if (prev->next == next) {
        if (prev->prev == next) {
            Point64 n = t.cross(s);
            Point64 m = (*prev->target - *source).cross(*next->target - *source);
            assert(!m.isZero());
            int64_t dot = n.dot(m);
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

Edge* findMaxAngle(HullState &state, bool ccw, const Vertex* start, const Point32& s, const Point64& rxs, const Point64& sxrxs, Rational64& minCot)
{
    Edge* minEdge = NULL;

    Edge* e = start->edges;
    if (e) {
        do {
            if (e->copy > state.mergeStamp) {
                Point32 t = *e->target - *start;
                Rational64 cot(t.dot(sxrxs), t.dot(rxs));
                if (cot.isNaN()) {
                    assert(ccw ? (t.dot(s) < 0) : (t.dot(s) > 0));
                }
                else {
                    int32_t cmp;
                    if (minEdge == NULL) {
                        minCot = cot;
                        minEdge = e;
                    }
                    else if ((cmp = cot.compare(minCot)) < 0) {
                        minCot = cot;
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

void findEdgeForCoplanarFaces(HullState &state, Vertex* c0, Vertex* c1, Edge*& e0, Edge*& e1, Vertex* stop0, Vertex* stop1)
{
    Edge* start0 = e0;
    Edge* start1 = e1;
    Point32 et0 = start0 ? start0->target->point : c0->point;
    Point32 et1 = start1 ? start1->target->point : c1->point;
    Point32 s = c1->point - c0->point;
    Point64 normal = ((start0 ? start0 : start1)->target->point - c0->point).cross(s);
    int64_t dist = c0->point.dot(normal);
    assert(!start1 || (start1->target->point.dot(normal) == dist));
    Point64 perp = s.cross(normal);
    assert(!perp.isZero());


    int64_t maxDot0 = et0.dot(perp);
    if (e0) {
        while (e0->target != stop0) {
            Edge* e = reverse_edge(e0)->prev;
            if (e->target->point.dot(normal) < dist) {
                break;
            }
            assert(e->target->point.dot(normal) == dist);
            if (e->copy == state.mergeStamp) {
                break;
            }
            int64_t dot = e->target->point.dot(perp);
            if (dot <= maxDot0) {
                break;
            }
            maxDot0 = dot;
            e0 = e;
            et0 = e->target->point;
        }
    }

    int64_t maxDot1 = et1.dot(perp);
    if (e1) {
        while (e1->target != stop1) {
            Edge* e = reverse_edge(e1)->next;
            if (e->target->point.dot(normal) < dist) {
                break;
            }
            assert(e->target->point.dot(normal) == dist);
            if (e->copy == state.mergeStamp) {
                break;
            }
            int64_t dot = e->target->point.dot(perp);
            if (dot <= maxDot1) {
                break;
            }
            maxDot1 = dot;
            e1 = e;
            et1 = e->target->point;
        }
    }


    int64_t dx = maxDot1 - maxDot0;
    if (dx > 0) {
        while (true) {
            int64_t dy = (et1 - et0).dot(s);

            if (e0 && (e0->target != stop0)) {
                Edge* f0 = reverse_edge(e0->next);
                if (f0->copy > state.mergeStamp) {
                    int64_t dx0 = (f0->target->point - et0).dot(perp);
                    int64_t dy0 = (f0->target->point - et0).dot(s);
                    if ((dx0 == 0) ? (dy0 < 0) : ((dx0 < 0) && (Rational64(dy0, dx0).compare(Rational64(dy, dx)) >= 0))) {
                        et0 = f0->target->point;
                        dx = (et1 - et0).dot(perp);
                        e0 = (e0 == start0) ? NULL : f0;
                        continue;
                    }
                }
            }

            if (e1 && (e1->target != stop1)) {
                Edge* f1 = reverse_edge(e1)->next;
                if (f1->copy > state.mergeStamp) {
                    Point32 d1 = f1->target->point - et1;
                    if (d1.dot(normal) == 0) {
                        int64_t dx1 = d1.dot(perp);
                        int64_t dy1 = d1.dot(s);
                        int64_t dxn = (f1->target->point - et0).dot(perp);
                        if ((dxn > 0) && ((dx1 == 0) ? (dy1 < 0) : ((dx1 < 0) && (Rational64(dy1, dx1).compare(Rational64(dy, dx)) > 0)))) {
                            e1 = f1;
                            et1 = e1->target->point;
                            dx = dxn;
                            continue;
                        }
                    }
                    else {
                        assert((e1 == start1) && (d1.dot(normal) < 0));
                    }
                }
            }

            break;
        }
    }
    else if (dx < 0) {
        while (true) {
            int64_t dy = (et1 - et0).dot(s);

            if (e1 && (e1->target != stop1)) {
                Edge* f1 = reverse_edge(e1->prev);
                if (f1->copy > state.mergeStamp) {
                    int64_t dx1 = (f1->target->point - et1).dot(perp);
                    int64_t dy1 = (f1->target->point - et1).dot(s);
                    if ((dx1 == 0) ? (dy1 > 0) : ((dx1 < 0) && (Rational64(dy1, dx1).compare(Rational64(dy, dx)) <= 0))) {
                        et1 = f1->target->point;
                        dx = (et1 - et0).dot(perp);
                        e1 = (e1 == start1) ? NULL : f1;
                        continue;
                    }
                }
            }

            if (e0 && (e0->target != stop0)) {
                Edge* f0 = reverse_edge(e0)->prev;
                if (f0->copy > state.mergeStamp) {
                    Point32 d0 = f0->target->point - et0;
                    if (d0.dot(normal) == 0) {
                        int64_t dx0 = d0.dot(perp);
                        int64_t dy0 = d0.dot(s);
                        int64_t dxn = (et1 - f0->target->point).dot(perp);
                        if ((dxn < 0) && ((dx0 == 0) ? (dy0 > 0) : ((dx0 < 0) && (Rational64(dy0, dx0).compare(Rational64(dy, dx)) < 0)))) {
                            e0 = f0;
                            et0 = e0->target->point;
                            dx = dxn;
                            continue;
                        }
                    }
                    else {
                        assert((e0 == start0) && (d0.dot(normal) < 0));
                    }
                }
            }

            break;
        }
    }
}

void merge(HullState &state, IntermediateHull& h0, IntermediateHull& h1)
{
    if (!h1.maxXy) {
        return;
    }
    if (!h0.maxXy) {
        h0 = h1;
        return;
    }

    state.mergeStamp--;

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

    if (mergeProjection(h0, h1, c0, c1)) {
        Point32 s = *c1 - *c0;
        Point64 normal = Point32(0, 0, -1).cross(s);
        Point64 t = s.cross(normal);
        assert(!t.isZero());

        Edge* e = c0->edges;
        Edge* start0 = NULL;
        if (e) {
            do {
                int64_t dot = (*e->target - *c0).dot(normal);
                assert(dot <= 0);
                if ((dot == 0) && ((*e->target - *c0).dot(t) > 0)) {
                    if (!start0 || (getOrientation(start0, e, s, Point32(0, 0, -1)) == CLOCKWISE)) {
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
                int64_t dot = (*e->target - *c1).dot(normal);
                assert(dot <= 0);
                if ((dot == 0) && ((*e->target - *c1).dot(t) > 0)) {
                    if (!start1 || (getOrientation(start1, e, s, Point32(0, 0, -1)) == COUNTER_CLOCKWISE)) {
                        start1 = e;
                    }
                }
                e = e->next;
            } while (e != c1->edges);
        }

        if (start0 || start1) {
            findEdgeForCoplanarFaces(state, c0, c1, start0, start1, NULL, NULL);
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
        Point32 s = *c1 - *c0;
        Point32 r = prevPoint - c0->point;
        Point64 rxs = r.cross(s);
        Point64 sxrxs = s.cross(rxs);

        Rational64 minCot0(0, 0);
        Edge* min0 = findMaxAngle(state, false, c0, s, rxs, sxrxs, minCot0);
        Rational64 minCot1(0, 0);
        Edge* min1 = findMaxAngle(state, true, c1, s, rxs, sxrxs, minCot1);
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
            int32_t cmp = !min0 ? 1 : !min1 ? -1 : minCot0.compare(minCot1);
            if (firstRun || ((cmp >= 0) ? !minCot1.isNegativeInfinity() : !minCot0.isNegativeInfinity())) {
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
                findEdgeForCoplanarFaces(state, c0, c1, e0, e1, NULL, NULL);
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

bool point_less(const Point32 &p, const Point32 &q)
{
    if (p.y != q.y) return p.y < q.y;
    if (p.x != q.x) return p.x < q.x;
    return p.z < q.z;
}

void sift_points(Point32 *points, size_t count, size_t root)
{
    while (root < count / 2) {
        size_t child = 2 * root + 1;
        if (child + 1 < count && point_less(points[child], points[child + 1])) ++child;
        if (!point_less(points[root], points[child])) return;
        std::swap(points[root], points[child]);
        root = child;
    }
}

void sort_points(Point32 *points, size_t count, unsigned budget)
{
    // Equal keys have no source ID or other payload. Recurse on the smaller
    // partition only. A heap pass bounds worst-case work without extra space.
    while (count > 16) {
        if (budget == 0) {
            for (size_t i = count / 2; i != 0; --i) sift_points(points, count, i - 1);
            for (size_t i = count - 1; i != 0; --i) {
                std::swap(points[0], points[i]);
                sift_points(points, i, 0);
            }
            return;
        }
        --budget;
        const Point32 pivot = points[(count - 1) / 2];
        ptrdiff_t a = -1, b = static_cast<ptrdiff_t>(count);
        for (;;) {
            do { ++a; } while (point_less(points[a], pivot));
            do { --b; } while (point_less(pivot, points[b]));
            if (a >= b) break;
            std::swap(points[a], points[b]);
        }
        const size_t left = static_cast<size_t>(b + 1);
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

deps_status compute(HullState &state, deps_rows vertices)
{
    Float3 min{1e30f, 1e30f, 1e30f}, max{-1e30f, -1e30f, -1e30f};
    const size_t count = vertices.count;
    for (size_t i = 0; i < count; ++i) {
        const double *xyz = coacd::deps_detail::row<double>(vertices, i);
        for (int axis = 0; axis < 3; ++axis) {
            const float p = static_cast<float>(xyz[axis]);
            if (p < min[axis]) min[axis] = p;
            if (max[axis] < p) max[axis] = p;
        }
    }
    Float3 s{};
    for (int axis = 0; axis < 3; ++axis) s[axis] = max[axis] - min[axis];
    // Preserve Bullet's axis ties and multiply by the rounded reciprocal.
    auto &grid = state.grid;
    grid.maxAxis = s[0] < s[1] ? (s[1] < s[2] ? 2 : 1) : (s[0] < s[2] ? 2 : 0);
    grid.minAxis = s[0] < s[1] ? (s[0] < s[2] ? 0 : 2) : (s[1] < s[2] ? 1 : 2);
    if (grid.minAxis == grid.maxAxis) grid.minAxis = (grid.maxAxis + 1) % 3;
    grid.medAxis = 3 - grid.maxAxis - grid.minAxis;
    for (int axis = 0; axis < 3; ++axis) {
        s[axis] *= (1.0f / 10216.0f);
        if ((grid.medAxis + 1) % 3 != grid.maxAxis) s[axis] *= -1;
        grid.scaling[axis] = s[axis];
        if (s[axis] != 0) s[axis] = 1.0f / s[axis];
        grid.center[axis] = (min[axis] + max[axis]) * 0.5f;
    }

    state.originalVertices = take<Vertex>(state.arena, count);
    if (!state.originalVertices) return DEPS_OUT_OF_MEMORY;
    const size_t mark = state.arena.used;
    Point32 *points = take<Point32>(state.arena, count);
    if (!points) return DEPS_OUT_OF_MEMORY;
    for (size_t i = 0; i < count; i++) {
        const double *xyz = coacd::deps_detail::row<double>(vertices, i);
        Float3 p{};
        for (int axis = 0; axis < 3; ++axis) {
            p[axis] = (static_cast<float>(xyz[axis]) - grid.center[axis]) * s[axis];
            if (!(p[axis] >= -10216 && p[axis] <= 10216)) return DEPS_ERROR;
        }
        new (&points[i]) Point32((int32_t)p[grid.medAxis], (int32_t)p[grid.maxAxis], (int32_t)p[grid.minAxis]);
    }
    sort_points(points, count, static_cast<unsigned>(2 * std::bit_width(count)));
    for (size_t i = 0; i < count; i++) {
        Vertex *v = new (&state.originalVertices[i]) Vertex;
        v->point = points[i];
    }
    state.arena.used = mark;

    state.mergeStamp = -3;

    IntermediateHull hull;
    computeInternal(state, 0, static_cast<int32_t>(count), hull);
    if (state.exhausted) return DEPS_OUT_OF_MEMORY;
    state.vertexList = hull.minXy;
    return DEPS_OK;
}

Float3 getCoordinates(const Grid &grid, Point32 point)
{
    Float3 p;
    p[grid.medAxis] = float(point.x);
    p[grid.maxAxis] = float(point.y);
    p[grid.minAxis] = float(point.z);
    // Two rounded operations, as in the original vector multiply then add.
    for (int axis = 0; axis < 3; ++axis) p[axis] *= grid.scaling[axis];
    for (int axis = 0; axis < 3; ++axis) p[axis] += grid.center[axis];
    return p;
}

constexpr size_t scratch_alignment = std::max({alignof(PreparedHull), alignof(Vertex), alignof(EdgePair), alignof(Point32)});

bool aligned_scratch(const void *scratch, size_t bytes)
{
    return bytes <= PTRDIFF_MAX && reinterpret_cast<uintptr_t>(scratch) % scratch_alignment == 0;
}

template<class T> bool valid_output(const deps_output *output)
{
    return output && output->size <= output->capacity &&
        output->capacity <= PTRDIFF_MAX / (3 * sizeof(T)) &&
        (!output->capacity || (output->data && reinterpret_cast<uintptr_t>(output->data) % alignof(T) == 0));
}

template<class Mark, class Emit> void walk_fan(Edge *start, Mark mark, Emit emit)
{
    const int a = reverse_edge(start)->target->copy;
    int b = start->target->copy;
    bool fan_open = true;
    mark(start);
    for (Edge *edge = reverse_edge(start)->prev; edge != start; edge = reverse_edge(edge)->prev) {
        const int c = edge->target->copy;
        if (c == a) fan_open = false;
        if (fan_open) emit(a, b, c);
        b = c;
        mark(edge);
    }
}

void prepare_faces(PreparedHull &hull)
{
    Edge **tail = &hull.faces;
    for (Vertex *v = hull.head; v; v = v->next) {
        Edge *first = v->edges;
        if (!first) continue;
        Edge *edge = first;
        do {
            Edge *next = edge->next;
            if (edge->copy < 0) {
                const size_t before = hull.counts.triangles;
                walk_fan(edge, [](Edge *f) { f->copy = 0; }, [&](int, int, int) { ++hull.counts.triangles; });
                if (hull.counts.triangles != before) {
                    // This cursor has read the vertex successor. Use each
                    // emitted face start's next link for the ordered face list.
                    // Fan traversal needs only reverse and prev links.
                    *tail = edge;
                    tail = &edge->next;
                }
            }
            edge = next;
        } while (edge != first);
    }
    *tail = nullptr;
}
} // namespace

extern "C" size_t deps_local_hull_scratch_alignment(void) { return scratch_alignment; }

extern "C" deps_status deps_local_hull_prepare(deps_rows xyz, void *scratch, size_t scratch_bytes,
                                               deps_hull_counts *counts, size_t *scratch_used)
{
    if (!counts || !xyz.count || !xyz.data || xyz.count > INT32_MAX / 6 || xyz.stride < sizeof(double) * 3 ||
        xyz.stride % alignof(double) || xyz.count > PTRDIFF_MAX / xyz.stride ||
        reinterpret_cast<uintptr_t>(xyz.data) % alignof(double)) return DEPS_ERROR;
    if (!scratch || !scratch_bytes) return DEPS_OUT_OF_MEMORY;
    if (!aligned_scratch(scratch, scratch_bytes)) return DEPS_ERROR;

    Arena arena{static_cast<unsigned char *>(scratch), scratch_bytes};
    auto *storage = take<PreparedHull>(arena, 1);
    if (!storage) return DEPS_OUT_OF_MEMORY;
    auto *prepared = new (storage) PreparedHull{};
    HullState hull{.arena = arena, .grid = prepared->grid};
    const auto status = compute(hull, xyz);
    if (status != DEPS_OK) return status;
    // Reuse the dead projection links for first-discovery output order.
    Vertex **tail = &prepared->head;
    auto visit = [&](Vertex *v) {
        if (v->copy >= 0) return;
        v->copy = static_cast<int32_t>(prepared->counts.points++);
        v->next = nullptr;
        *tail = v;
        tail = &v->next;
    };
    visit(hull.vertexList);
    for (Vertex *v = prepared->head; v; v = v->next) {
        Edge *first = v->edges;
        if (!first) continue;
        Edge *e = first;
        do {
            visit(e->target);
            e = e->next;
        } while (e != first);
    }
    prepare_faces(*prepared);
    prepared->bytes_used = arena.peak;
    *counts = prepared->counts;
    if (scratch_used) *scratch_used = arena.peak;
    return DEPS_OK;
}

extern "C" deps_status deps_local_hull_emit(void *scratch, size_t scratch_bytes,
                                            deps_output *points, deps_output *triangles)
{
    if (points == triangles || !valid_output<double>(points) || !valid_output<int>(triangles) ||
        !aligned_scratch(scratch, scratch_bytes)) return DEPS_ERROR;
    if (!scratch || scratch_bytes < sizeof(PreparedHull)) return DEPS_OUT_OF_MEMORY;
    auto &hull = *static_cast<PreparedHull *>(scratch);
    if (!hull.head) return DEPS_ERROR;
    if (scratch_bytes < hull.bytes_used || hull.counts.points > points->capacity - points->size ||
        hull.counts.triangles > triangles->capacity - triangles->size) return DEPS_OUT_OF_MEMORY;

    auto *coords = static_cast<unsigned char *>(points->data) + 3 * sizeof(double) * points->size;
    for (const Vertex *v = hull.head; v; v = v->next) {
        const auto p = getCoordinates(hull.grid, v->point);
        const double row[]{p[0], p[1], p[2]};
        std::memcpy(coords, row, sizeof(row));
        coords += sizeof(row);
    }
    for (Edge *face = hull.faces; face; face = face->next) {
        walk_fan(face, [](Edge *) {}, [&](int a, int b, int c) {
            const int row[]{a, b, c};
            auto *dst = static_cast<unsigned char *>(triangles->data) + sizeof(row) * triangles->size++;
            std::memcpy(dst, row, sizeof(row));
        });
    }
    points->size += hull.counts.points;
    hull.head = nullptr;
    return DEPS_OK;
}

extern "C" deps_status deps_local_hull(deps_rows xyz, void *scratch, size_t scratch_bytes,
                                       deps_output *points, deps_output *triangles, size_t *scratch_used)
{
    if (points == triangles || !valid_output<double>(points) || !valid_output<int>(triangles)) return DEPS_ERROR;
    size_t used = 0;
    if (xyz.count) {
        deps_hull_counts counts;
        auto status = deps_local_hull_prepare(xyz, scratch, scratch_bytes, &counts, &used);
        if (status != DEPS_OK) return status;
        status = deps_local_hull_emit(scratch, scratch_bytes, points, triangles);
        if (status != DEPS_OK) return status;
    }
    if (scratch_used) *scratch_used = used;
    return DEPS_OK;
}
