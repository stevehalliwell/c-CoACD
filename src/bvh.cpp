#include "bvh.h"
#include "scratch_arena.h"
#include "triangle_intersection.h"
#include <memory>
#include <new>
#include <stdexcept>
#include <type_traits>

namespace coacd
{
    static std::array<float, 3> predicate_point(vec3d p)
    {
        return {float(p[0]), float(p[1]), float(p[2])};
    }

    BVH::BVH(std::span<const vec3d> vertices, std::span<const vec3i> faces)
        : points(vertices), triangles(faces.begin(), faces.end())
    {
        BuildBVH();
    }

    BVH::BVH(std::span<const vec3d> vertices, std::span<const vec3i> faces, scratch_arena &scratch)
        : points(vertices), triangles(faces.begin(), faces.end())
    {
        BuildBVH(&scratch);
    }

    void BVH::BuildBVH()
    {
        BuildBVH(nullptr);
    }

    void BVH::BuildBVH(scratch_arena *scratch)
    {
        const int N = triangles.size();
        bvhNode.resize(N * 2 - 1);
        rootNodeIdx = 0;
        nodesUsed = 1;

        const size_t mark = scratch ? scratch->used : 0;
        {
            static_assert(std::is_trivial_v<vec3d>);
            std::unique_ptr<vec3d[]> owned;
            std::span<vec3d> centroids;
            if (scratch)
            {
                void *rows = scratch_take(scratch, N, sizeof(vec3d), alignof(vec3d));
                if (!rows) throw std::bad_alloc{};
                centroids = {::new (rows) vec3d[N], size_t(N)};
            }
            else
            {
                owned = std::make_unique_for_overwrite<vec3d[]>(N);
                centroids = {owned.get(), size_t(N)};
            }

            // No allocations after taking the centroid rows. Queries do not need them.
            for (int i = 0; i < N; i++)
            {
                const vec3i tri = triangles[i];
                for (int j = 0; j < 3; j++)
                    centroids[i][j] = (points[tri[0]][j] + points[tri[1]][j] + points[tri[2]][j]) / 3.0f;
            }
            BVHNode &root = bvhNode[rootNodeIdx];
            root.left = root.right = 0;
            root.firstTri = 0, root.numTri = N;
            UpdateNodeBounds(rootNodeIdx);
            Subdivide(rootNodeIdx, centroids);
        }
        if (scratch) scratch_rewind(scratch, mark);
    }

    void BVH::UpdateNodeBounds(int nodeIdx)
    {
        BVHNode &node = bvhNode[nodeIdx];
        node.aabbMin[0] = node.aabbMin[1] = node.aabbMin[2] = 1e10;
        node.aabbMax[0] = node.aabbMax[1] = node.aabbMax[2] = -1e10;
        for (int first = node.firstTri, i = 0; i < node.numTri; i++)
        {
            const vec3i tri = triangles[first + i];
            for (int j = 0; j < 3; j++)
            {
                for (int k = 0; k < 3; k++)
                {
                    node.aabbMin[j] = min(node.aabbMin[j], points[tri[k]][j]);
                    node.aabbMax[j] = max(node.aabbMax[j], points[tri[k]][j]);
                }
            }
        }
    }

    void BVH::Subdivide(int nodeIdx, std::span<vec3d> centroids)
    {
        // terminate recursion
        BVHNode &node = bvhNode[nodeIdx];
        if (node.numTri <= 2)
        {
            return;
        }
        // determine split axis and position
        double extent[3] = {node.aabbMax[0] - node.aabbMin[0], node.aabbMax[1] - node.aabbMin[1], node.aabbMax[2] - node.aabbMin[2]};
        int axes[3];
        if (extent[1] > extent[0])
        {
            axes[0] = 1;
            axes[1] = 0;
        }
        else
        {
            axes[0] = 0;
            axes[1] = 1;
        }
        if (extent[2] > extent[axes[1]])
        {
            axes[2] = axes[1];
            if (extent[2] > extent[axes[0]])
            {
                axes[1] = axes[0];
                axes[0] = 2;
            }
            else
                axes[1] = 2;
        }
        else
            axes[2] = 2;

        // travers all the axes from widest to narrowest, in case long thin triangles problem
        for (int ax = 0; ax < 3; ax++)
        {
            int axis = axes[ax];
            double splitPos = node.aabbMin[axis] + extent[axis] * 0.5;
            // in-place partition
            int i = node.firstTri;
            int j = i + node.numTri - 1;
            while (i <= j)
            {
                if (centroids[i][axis] < splitPos)
                    i++;
                else
                {
                    std::swap(triangles[i], triangles[j]);
                    std::swap(centroids[i], centroids[j--]);
                }
            }

            // abort split if one of the sides is empty
            int leftCount = i - node.firstTri;
            if ((leftCount == 0 || leftCount == node.numTri) && ax != 2)
            {
                continue;
            }
            else if ((leftCount == 0 || leftCount == node.numTri) && ax == 2)
            {
                return;
            }

            // create child nodes
            int leftChildIdx = nodesUsed++;
            int rightChildIdx = nodesUsed++;
            bvhNode[leftChildIdx].firstTri = node.firstTri;
            bvhNode[leftChildIdx].numTri = leftCount;
            bvhNode[rightChildIdx].firstTri = i;
            bvhNode[rightChildIdx].numTri = node.numTri - leftCount;
            node.left = leftChildIdx;
            node.right = rightChildIdx;
            node.numTri = 0;
            // update bounds
            UpdateNodeBounds(leftChildIdx);
            UpdateNodeBounds(rightChildIdx);
            // recurse
            Subdivide(leftChildIdx, centroids);
            Subdivide(rightChildIdx, centroids);
            break;
        }
    }

    bool isOverlap1D(double xmin1, double xmin2, double xmax1, double xmax2)
    {
        assert(xmin1 <= xmax1 && xmin2 <= xmax2);
        return (xmin1 <= xmax2 && xmax1 >= xmin2);
    }
    bool isOverlap3D(vec3d aabbMin1, vec3d aabbMin2, vec3d aabbMax1, vec3d aabbMax2)
    {
        assert(aabbMin1[0] <= aabbMax1[0] && aabbMin1[1] <= aabbMax1[1] && aabbMin1[2] <= aabbMax1[2] && aabbMin2[0] <= aabbMax2[0] && aabbMin2[1] <= aabbMax2[1] && aabbMin2[2] <= aabbMax2[2]);
        return (isOverlap1D(aabbMin1[0], aabbMin2[0], aabbMax1[0], aabbMax2[0]) &&
                isOverlap1D(aabbMin1[1], aabbMin2[1], aabbMax1[1], aabbMax2[1]) &&
                isOverlap1D(aabbMin1[2], aabbMin2[2], aabbMax1[2], aabbMax2[2]));
    }

    bool BVH::IntersectBVH(const vec3i &triangleIdx)
    {
        // The query bounds do not depend on the node visited.
        vec3d tri_aabbMin = {1e10, 1e10, 1e10};
        vec3d tri_aabbMax = {-1e10, -1e10, -1e10};
        for (int j = 0; j < 3; j++)
            for (int i = 0; i < 3; i++)
            {
                tri_aabbMin[i] = min(tri_aabbMin[i], points[triangleIdx[j]][i]);
                tri_aabbMax[i] = max(tri_aabbMax[i], points[triangleIdx[j]][i]);
            }
        return IntersectNode(triangleIdx, rootNodeIdx, tri_aabbMin, tri_aabbMax);
    }

    bool BVH::IntersectNode(const vec3i &triangleIdx, int nodeIdx, const vec3d &queryMin, const vec3d &queryMax)
    {
        BVHNode &node = bvhNode[nodeIdx];
        if (!isOverlap3D(queryMin, node.aabbMin, queryMax, node.aabbMax))
            return false;
        if (node.isLeaf())
        {
            for (int i = 0; i < node.numTri; i++)
            {
                const vec3i t0 = triangleIdx;
                const vec3i t1 = triangles[node.firstTri + i];
                const vec3d p0_0 = points[t0[0]];
                const vec3d p0_1 = points[t0[1]];
                const vec3d p0_2 = points[t0[2]];
                const vec3d p1_0 = points[t1[0]];
                const vec3d p1_1 = points[t1[1]];
                const vec3d p1_2 = points[t1[2]];

                const auto v0 = predicate_point(p0_0), v1 = predicate_point(p0_1), v2 = predicate_point(p0_2);
                const auto u0 = predicate_point(p1_0), u1 = predicate_point(p1_1), u2 = predicate_point(p1_2);

                if (t0[0] != t1[0] && t0[0] != t1[1] && t0[0] != t1[2] &&
                    t0[1] != t1[0] && t0[1] != t1[1] && t0[1] != t1[2] &&
                    t0[2] != t1[0] && t0[2] != t1[1] && t0[2] != t1[2] &&
                    !SamePointDetect(p0_0, p1_0) && !SamePointDetect(p0_0, p1_1) && !SamePointDetect(p0_0, p1_2) &&
                    !SamePointDetect(p0_1, p1_0) && !SamePointDetect(p0_1, p1_1) && !SamePointDetect(p0_1, p1_2) &&
                    !SamePointDetect(p0_2, p1_0) && !SamePointDetect(p0_2, p1_1) && !SamePointDetect(p0_2, p1_2))
                {
                    switch (triangle_intersects(v0.data(), v1.data(), v2.data(), u0.data(), u1.data(), u2.data()))
                    {
                    case TRIANGLE_SEPARATE: break;
                    case TRIANGLE_INTERSECTS: return true;
                    case TRIANGLE_NO_NORMALS: throw std::logic_error("unexpected code path was hit");
                    case TRIANGLE_UNRESOLVED_COPLANAR:
                        throw std::logic_error("triangles are coplanar (!?). This is an ERROR, as this case should have been dealt with by the caller");
                    }
                }
            }
            return false;
        }
        else
        {
            if (node.left != -1)
            {
                bool left_intersect = IntersectNode(triangleIdx, node.left, queryMin, queryMax);
                if (left_intersect)
                    return true;
            }
            if (node.right != -1)
            {
                bool right_intersect = IntersectNode(triangleIdx, node.right, queryMin, queryMax);
                return right_intersect;
            }
            return false;
        }
    }
}
