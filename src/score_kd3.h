#pragma once

// Local 3D KD tree. Preserve split swaps, leaf order and FP expressions.
// See score_kd3.license.txt for provenance.
#include "score_distance.h"
#include <algorithm>
#include <cstdint>
#include <new>

namespace coacd::score_detail
{
    constexpr uint32_t kd_leaf = UINT32_MAX;
    constexpr uint32_t kd_leaf_size = 10;
    constexpr size_t kd_inline_frames = 64;

    struct KdNode {
        double low, high;
        uint32_t split, left, right, axis;
    };
    struct KdBounds { double low[3], high[3]; };
    struct KdTree {
        deps_rows points;
        KdNode *nodes;
        uint32_t *ids;
        KdBounds bounds;
        uint32_t root;
    };
    struct KdBuildFrame {
        KdBounds box, left_box;
        double cut;
        uint32_t first, end, split, phase;
    };
    struct KdSearchFrame {
        double bound, cut, prior;
        uint32_t root, first, end, axis;
        bool restore;
    };
    // Builds and queries never use frames concurrently, even with two live trees.
    union KdFrame { KdBuildFrame build; KdSearchFrame search; };

    // Every branch has a distinct cut between adjacent rows in the final
    // permutation. Reserve n-1 branch slots without counting or moving nodes.
    // Place nodes first, then row IDs. Round up for packing two trees.
    static inline bool kd_bytes(size_t n, size_t *bytes)
    {
        const size_t slots = n > kd_leaf_size ? n - 1 : 0;
        constexpr size_t alignment = alignof(KdNode);
        constexpr size_t limit = PTRDIFF_MAX - (alignment - 1);
        if (n >= kd_leaf || n > limit / sizeof(uint32_t)) return false;
        const size_t ids = n * sizeof(uint32_t);
        if (slots > (limit - ids) / sizeof(KdNode)) return false;
        *bytes = (slots * sizeof(KdNode) + ids + alignment - 1) & ~(alignment - 1);
        return true;
    }

    static inline const double *kd_point(const KdTree *tree, uint32_t i)
    {
        return deps_detail::row<double>(tree->points, tree->ids[i]);
    }

    static inline void kd_axis_bounds(const KdTree *tree, uint32_t first, uint32_t end, unsigned axis,
                                      double *low, double *high)
    {
        *low = *high = kd_point(tree, first)[axis];
        for (uint32_t i = first + 1; i < end; ++i) {
            const double v = kd_point(tree, i)[axis];
            if (v < *low) *low = v;
            if (v > *high) *high = v;
        }
    }

    static inline KdBounds kd_bounds(const KdTree *tree, uint32_t first, uint32_t end)
    {
        KdBounds box;
        const double *p = kd_point(tree, first);
        for (unsigned axis = 0; axis < 3; ++axis) box.low[axis] = box.high[axis] = p[axis];
        for (uint32_t i = first + 1; i < end; ++i) {
            p = kd_point(tree, i);
            for (unsigned axis = 0; axis < 3; ++axis) {
                if (p[axis] < box.low[axis]) box.low[axis] = p[axis];
                if (p[axis] > box.high[axis]) box.high[axis] = p[axis];
            }
        }
        return box;
    }

    static inline uint32_t kd_partition(KdTree *tree, uint32_t first, uint32_t end, unsigned axis, double cut)
    {
        // Two passes: first move <cut left, then move ==cut next. Check the
        // right offset before decrement to preserve the original unsigned loop.
        uint32_t left = 0;
        const uint32_t n = end - first;
        uint32_t limit[2];
        for (int pass = 0; pass < 2; ++pass) {
            uint32_t right = n - 1;
            for (;;) {
                while (left <= right) {
                    const double v = kd_point(tree, first + left)[axis];
                    if (!(pass == 0 ? v < cut : v <= cut)) break;
                    ++left;
                }
                while (right && left <= right) {
                    const double v = kd_point(tree, first + right)[axis];
                    if (!(pass == 0 ? v >= cut : v > cut)) break;
                    --right;
                }
                if (left > right || !right) break;
                std::swap(tree->ids[first + left], tree->ids[first + right]);
                ++left;
                --right;
            }
            limit[pass] = left;
        }
        return first + std::clamp(n / 2, limit[0], limit[1]);
    }

    static inline unsigned kd_axis(const KdTree *tree, const KdBuildFrame &frame)
    {
        double span[3];
        for (unsigned i = 0; i < 3; ++i) span[i] = frame.box.high[i] - frame.box.low[i];
        const double max_span = std::max(span[0], std::max(span[1], span[2]));
        double spread = -1;
        unsigned axis = 0;
        for (unsigned i = 0; i < 3; ++i) {
            if (span[i] > (1 - 0.00001) * max_span) {
                double low, high;
                kd_axis_bounds(tree, frame.first, frame.end, i, &low, &high);
                if (high - low > spread) {
                    spread = high - low;
                    axis = i;
                }
            }
        }
        return axis;
    }

    static deps_status kd_divide(KdTree *tree, KdFrame *frames, size_t capacity)
    {
        if (!capacity) return DEPS_OUT_OF_MEMORY;
        ::new (&frames[0].build) KdBuildFrame{tree->bounds, {}, 0, 0, static_cast<uint32_t>(tree->points.count), 0, 0};
        size_t depth = 1;
        uint32_t root = kd_leaf;
        KdBounds child{};
        while (depth) {
            auto &frame = frames[depth - 1].build;
            if (frame.phase == 0) {
                if (frame.end - frame.first <= kd_leaf_size) {
                    child = kd_bounds(tree, frame.first, frame.end);
                    root = kd_leaf;
                    --depth;
                    continue;
                }
                if (depth == capacity) return DEPS_OUT_OF_MEMORY;
                const unsigned axis = kd_axis(tree, frame);
                double low, high;
                kd_axis_bounds(tree, frame.first, frame.end, axis, &low, &high);
                frame.cut = std::clamp((frame.box.low[axis] + frame.box.high[axis]) / 2, low, high);
                frame.split = kd_partition(tree, frame.first, frame.end, axis, frame.cut);
                if (frame.split == frame.first || frame.split == frame.end) return DEPS_ERROR;
                auto &node = tree->nodes[frame.split - 1];
                node.axis = axis;
                node.split = frame.split;
                auto box = frame.box;
                box.high[axis] = frame.cut;
                frame.phase = 1;
                ::new (&frames[depth++].build) KdBuildFrame{box, {}, 0, frame.first, frame.split, 0, 0};
            } else {
                auto &node = tree->nodes[frame.split - 1];
                if (frame.phase == 1) {
                    // Left child used this frame slot and has returned.
                    node.left = root;
                    frame.left_box = child;
                    auto box = frame.box;
                    box.low[node.axis] = frame.cut;
                    frame.phase = 2;
                    ::new (&frames[depth++].build) KdBuildFrame{box, {}, 0, frame.split, frame.end, 0, 0};
                } else {
                    node.right = root;
                    node.low = frame.left_box.high[node.axis];
                    node.high = child.low[node.axis];
                    for (unsigned i = 0; i < 3; ++i) {
                        child.low[i] = std::min(frame.left_box.low[i], child.low[i]);
                        child.high[i] = std::max(frame.left_box.high[i], child.high[i]);
                    }
                    root = frame.split - 1;
                    --depth;
                }
            }
        }
        tree->root = root;
        tree->bounds = child;
        return DEPS_OK;
    }

    // Borrows input and aligned scratch until last query. No allocation or
    // publication on exhaustion. Scratch contents may change on build error.
    static inline deps_status kd_build(deps_rows points, void *block, size_t capacity, KdFrame *frames, size_t frame_capacity, KdTree *out)
    {
        size_t required;
        if (!kd_bytes(points.count, &required) || capacity < required || (required && !block)) return DEPS_OUT_OF_MEMORY;
        if (reinterpret_cast<uintptr_t>(block) % alignof(KdNode)) return DEPS_ERROR;
        KdTree tree{points, nullptr, nullptr, {}, kd_leaf};
        if (points.count) {
            const auto slots = points.count > kd_leaf_size ? points.count - 1 : 0;
            if (slots) tree.nodes = ::new (block) KdNode[slots];
            tree.ids = ::new (static_cast<unsigned char *>(block) + slots * sizeof(KdNode)) uint32_t[points.count];
            for (uint32_t i = 0; i < points.count; ++i) tree.ids[i] = i;
            tree.bounds = kd_bounds(&tree, 0, static_cast<uint32_t>(points.count));
            const auto status = kd_divide(&tree, frames, frame_capacity);
            if (status != DEPS_OK) return status;
        }
        *out = tree;
        return DEPS_OK;
    }

    struct KdQuery {
        const double *point;
        double axis_dist[3];
        size_t *ids, count, limit;
        double *squared;
    };

    static inline void kd_insert(KdQuery *query, double distance, size_t id)
    {
        size_t i = query->count;
        for (; i && query->squared[i - 1] > distance; --i) {
            if (i < query->limit) {
                query->squared[i] = query->squared[i - 1];
                query->ids[i] = query->ids[i - 1];
            }
        }
        if (i < query->limit) {
            query->squared[i] = distance;
            query->ids[i] = id;
        }
        if (query->count < query->limit) ++query->count;
    }

    // The successful build already proved the same frame span is large enough.
    static void kd_search(const KdTree *tree, KdQuery *query, double bound, KdFrame *frames)
    {
        uint32_t root = tree->root, first = 0, end = static_cast<uint32_t>(tree->points.count);
        size_t depth = 0;
        for (;;) {
            while (root != kd_leaf) {
                const auto &node = tree->nodes[root];
                const unsigned axis = node.axis;
                const double d1 = query->point[axis] - node.low;
                const double d2 = query->point[axis] - node.high;
                const bool left_first = (d1 + d2) < 0;
                const double delta = left_first ? d2 : d1;
                const double cut = delta * delta;
                const double prior = query->axis_dist[axis];
                ::new (&frames[depth++].search) KdSearchFrame{bound + cut - prior, cut, prior,
                    left_first ? node.right : node.left, left_first ? node.split : first,
                    left_first ? end : node.split, axis, false};
                root = left_first ? node.left : node.right;
                if (left_first) end = node.split;
                else first = node.split;
            }
            const double worst = query->squared[query->limit - 1];
            for (uint32_t i = first; i < end; ++i) {
                const double distance = squared_distance(query->point, kd_point(tree, i));
                if (distance < worst) kd_insert(query, distance, tree->ids[i]);
            }
            for (;;) {
                if (!depth) return;
                auto &next = frames[depth - 1].search;
                if (next.restore) query->axis_dist[next.axis] = next.prior;
                else if (next.bound <= query->squared[query->limit - 1]) {
                    query->axis_dist[next.axis] = next.cut;
                    next.restore = true;
                    bound = next.bound;
                    root = next.root;
                    first = next.first;
                    end = next.end;
                    break;
                }
                --depth;
            }
        }
    }

    static inline size_t kd_nearest(const KdTree *tree, const double *p, size_t k, size_t *ids, double *squared, KdFrame *frames)
    {
        if (!k) return 0;
        squared[k - 1] = DBL_MAX;
        if (!tree->points.count) return 0;
        KdQuery query{p, {}, ids, 0, k, squared};
        double bound = 0;
        for (unsigned i = 0; i < 3; ++i) {
            double delta;
            if (p[i] < tree->bounds.low[i]) delta = p[i] - tree->bounds.low[i];
            else if (p[i] > tree->bounds.high[i]) delta = p[i] - tree->bounds.high[i];
            else continue;
            query.axis_dist[i] = delta * delta;
            bound += query.axis_dist[i];
        }
        kd_search(tree, &query, bound, frames);
        return query.count;
    }
}
