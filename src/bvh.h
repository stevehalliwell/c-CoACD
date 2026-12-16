#pragma once
#include "shape.h"
#include <span>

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
        vector<vec3d> centroids;
        int rootNodeIdx, nodesUsed;

        // Points outlive the tree. Copy triangle rows before partitioning them.
        BVH(std::span<const vec3d> vertices, std::span<const vec3i> faces);
        void BuildBVH();
        void UpdateNodeBounds(int nodeIdx);
        void Subdivide(int nodeIdx);

        bool IntersectBVH(const vec3i &triangle);

    private:
        bool IntersectNode(const vec3i &triangle, int nodeIdx, const vec3d &queryMin, const vec3d &queryMax);
    };
}
