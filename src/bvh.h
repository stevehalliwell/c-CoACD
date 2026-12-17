#pragma once
#include "shape.h"
#include <span>

struct scratch_arena;

namespace coacd
{

    class BVHNode
    {
    public:
        vec3d aabbMin, aabbMax;
        int left, right, firstTri, numTri;
        bool isLeaf() { return numTri > 0; };
    };

    class BVH
    {
    public:
        std::span<const vec3d> points;
        vector<vec3i> triangles;
        vector<BVHNode> bvhNode;
        int rootNodeIdx, nodesUsed;

        // Points outlive the tree. Copy triangle rows before partitioning them.
        BVH(std::span<const vec3d> vertices, std::span<const vec3i> faces);
        // Borrow centroid storage only during build. Restore the mark; throw bad_alloc on shortage.
        BVH(std::span<const vec3d> vertices, std::span<const vec3i> faces, scratch_arena &scratch);
        void BuildBVH();
        void UpdateNodeBounds(int nodeIdx);

        bool IntersectBVH(const vec3i &triangle);

    private:
        void BuildBVH(scratch_arena *scratch);
        void Subdivide(int nodeIdx, std::span<vec3d> centroids);
        bool IntersectNode(const vec3i &triangle, int nodeIdx, const vec3d &queryMin, const vec3d &queryMax);
    };
}
