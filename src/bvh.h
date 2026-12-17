#pragma once
#include "shape.h"
#include "triangle_intersection.h"
#include <span>

struct scratch_arena;

namespace coacd
{

    struct BVHNode
    {
        vec3d aabbMin, aabbMax;
        int left, right, firstTri, numTri;
    };

    struct BVHBuildRows
    {
        std::span<const vec3d> points;
        std::span<vec3i> triangles;
        std::span<BVHNode> nodes;
        std::span<vec3d> centroids;
    };

    struct BVHView
    {
        std::span<const vec3d> points;
        std::span<const vec3i> triangles;
        std::span<const BVHNode> nodes;
    };

    // Rows must not overlap. Triangle indices must index points. For N faces,
    // require at least 2*N-1 node rows and N centroid rows. Build permutes
    // triangles in place. Root is node 0; return the initialized node count.
    // Return 0 without writes for an unsupported count or short span.
    [[nodiscard]] int bvh_build(BVHBuildRows rows) noexcept;

    // Use the built node prefix. Query indices must index view.points.
    // Return the first hit or predicate error in traversal order.
    [[nodiscard]] triangle_intersection_result bvh_intersect(const BVHView &view, const vec3i &triangle) noexcept;

    class BVH
    {
    public:

        // Points outlive the tree. Copy triangle rows before partitioning them.
        BVH(std::span<const vec3d> vertices, std::span<const vec3i> faces);
        // Borrow centroid storage only during build. Restore the mark; throw bad_alloc on shortage.
        BVH(std::span<const vec3d> vertices, std::span<const vec3i> faces, scratch_arena &scratch);
        void BuildBVH();
        // View expires on rebuild or owner destruction.
        BVHView view() const & { return {points, triangles, std::span(bvhNode).first(nodesUsed)}; }
        BVHView view() const && = delete;
        bool IntersectBVH(const vec3i &triangle);

    private:
        std::span<const vec3d> points;
        vector<vec3i> triangles;
        vector<BVHNode> bvhNode;
        int nodesUsed;

        void BuildBVH(scratch_arena *scratch);
    };
}
