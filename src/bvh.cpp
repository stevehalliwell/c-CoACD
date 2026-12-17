#include "bvh.h"
#include "scratch_arena.h"
#include <limits>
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

    // Node IDs and triangle ranges use int, including the maximum node count.
    static constexpr size_t maxBVHFaces = size_t(std::numeric_limits<int>::max()) / 2 + 1;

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
        const size_t N = triangles.size();
        if (N > maxBVHFaces) throw std::length_error("Too many triangles for BVH");
        // Preserve the original vector length_error for an empty tree.
        bvhNode.resize(N ? N * 2 - 1 : std::numeric_limits<size_t>::max());

        const size_t mark = scratch ? scratch->used : 0;
        {
            static_assert(std::is_trivial_v<vec3d>);
            std::unique_ptr<vec3d[]> owned;
            std::span<vec3d> centroids;
            if (scratch)
            {
                void *rows = scratch_take(scratch, N, sizeof(vec3d), alignof(vec3d));
                if (!rows) throw std::bad_alloc{};
                centroids = {::new (rows) vec3d[N], N};
            }
            else
            {
                owned = std::make_unique_for_overwrite<vec3d[]>(N);
                centroids = {owned.get(), N};
            }
            nodesUsed = bvh_build({points, triangles, bvhNode, centroids});
        }
        if (scratch) scratch_rewind(scratch, mark);
        assert(nodesUsed > 0);
    }

    static void update_node_bounds(const BVHBuildRows &rows, int nodeIdx)
    {
        BVHNode &node = rows.nodes[nodeIdx];
        node.aabbMin[0] = node.aabbMin[1] = node.aabbMin[2] = 1e10;
        node.aabbMax[0] = node.aabbMax[1] = node.aabbMax[2] = -1e10;
        for (int first = node.firstTri, i = 0; i < node.numTri; i++)
        {
            const vec3i tri = rows.triangles[first + i];
            for (int j = 0; j < 3; j++)
            {
                for (int k = 0; k < 3; k++)
                {
                    node.aabbMin[j] = min(node.aabbMin[j], rows.points[tri[k]][j]);
                    node.aabbMax[j] = max(node.aabbMax[j], rows.points[tri[k]][j]);
                }
            }
        }
    }

    static void subdivide(const BVHBuildRows &rows, int nodeIdx, int &nodesUsed)
    {
        // terminate recursion
        BVHNode &node = rows.nodes[nodeIdx];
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
                if (rows.centroids[i][axis] < splitPos)
                    i++;
                else
                {
                    std::swap(rows.triangles[i], rows.triangles[j]);
                    std::swap(rows.centroids[i], rows.centroids[j--]);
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
            BVHNode &left = rows.nodes[leftChildIdx], &right = rows.nodes[rightChildIdx];
            left.left = left.right = right.left = right.right = 0;
            left.firstTri = node.firstTri;
            left.numTri = leftCount;
            right.firstTri = i;
            right.numTri = node.numTri - leftCount;
            node.left = leftChildIdx;
            node.right = rightChildIdx;
            node.numTri = 0;
            // update bounds
            update_node_bounds(rows, leftChildIdx);
            update_node_bounds(rows, rightChildIdx);
            // recurse
            subdivide(rows, leftChildIdx, nodesUsed);
            subdivide(rows, rightChildIdx, nodesUsed);
            break;
        }
    }

    int bvh_build(BVHBuildRows rows) noexcept
    {
        const size_t count = rows.triangles.size();
        if (!count || count > maxBVHFaces || rows.nodes.size() < count * 2 - 1 || rows.centroids.size() < count)
            return 0;
        for (size_t i = 0; i < count; i++)
        {
            const vec3i tri = rows.triangles[i];
            for (int j = 0; j < 3; j++)
                rows.centroids[i][j] = (rows.points[tri[0]][j] + rows.points[tri[1]][j] + rows.points[tri[2]][j]) / 3.0f;
        }
        BVHNode &root = rows.nodes[0];
        root.left = root.right = 0;
        root.firstTri = 0;
        root.numTri = int(count);
        update_node_bounds(rows, 0);
        int nodesUsed = 1;
        subdivide(rows, 0, nodesUsed);
        return nodesUsed;
    }

    static bool isOverlap1D(double xmin1, double xmin2, double xmax1, double xmax2)
    {
        assert(xmin1 <= xmax1 && xmin2 <= xmax2);
        return (xmin1 <= xmax2 && xmax1 >= xmin2);
    }
    static bool isOverlap3D(vec3d aabbMin1, vec3d aabbMin2, vec3d aabbMax1, vec3d aabbMax2)
    {
        assert(aabbMin1[0] <= aabbMax1[0] && aabbMin1[1] <= aabbMax1[1] && aabbMin1[2] <= aabbMax1[2] && aabbMin2[0] <= aabbMax2[0] && aabbMin2[1] <= aabbMax2[1] && aabbMin2[2] <= aabbMax2[2]);
        return (isOverlap1D(aabbMin1[0], aabbMin2[0], aabbMax1[0], aabbMax2[0]) &&
                isOverlap1D(aabbMin1[1], aabbMin2[1], aabbMax1[1], aabbMax2[1]) &&
                isOverlap1D(aabbMin1[2], aabbMin2[2], aabbMax1[2], aabbMax2[2]));
    }

    static triangle_intersection_result intersect_node(const BVHView &view, const vec3i &triangleIdx, int nodeIdx,
                                                        const vec3d &queryMin, const vec3d &queryMax)
    {
        const BVHNode &node = view.nodes[nodeIdx];
        if (!isOverlap3D(queryMin, node.aabbMin, queryMax, node.aabbMax))
            return TRIANGLE_SEPARATE;
        if (node.numTri > 0)
        {
            for (int i = 0; i < node.numTri; i++)
            {
                const vec3i t0 = triangleIdx;
                const vec3i t1 = view.triangles[node.firstTri + i];
                const vec3d p0_0 = view.points[t0[0]];
                const vec3d p0_1 = view.points[t0[1]];
                const vec3d p0_2 = view.points[t0[2]];
                const vec3d p1_0 = view.points[t1[0]];
                const vec3d p1_1 = view.points[t1[1]];
                const vec3d p1_2 = view.points[t1[2]];

                const auto v0 = predicate_point(p0_0), v1 = predicate_point(p0_1), v2 = predicate_point(p0_2);
                const auto u0 = predicate_point(p1_0), u1 = predicate_point(p1_1), u2 = predicate_point(p1_2);

                if (t0[0] != t1[0] && t0[0] != t1[1] && t0[0] != t1[2] &&
                    t0[1] != t1[0] && t0[1] != t1[1] && t0[1] != t1[2] &&
                    t0[2] != t1[0] && t0[2] != t1[1] && t0[2] != t1[2] &&
                    !SamePointDetect(p0_0, p1_0) && !SamePointDetect(p0_0, p1_1) && !SamePointDetect(p0_0, p1_2) &&
                    !SamePointDetect(p0_1, p1_0) && !SamePointDetect(p0_1, p1_1) && !SamePointDetect(p0_1, p1_2) &&
                    !SamePointDetect(p0_2, p1_0) && !SamePointDetect(p0_2, p1_1) && !SamePointDetect(p0_2, p1_2))
                {
                    const auto result = triangle_intersects(v0.data(), v1.data(), v2.data(), u0.data(), u1.data(), u2.data());
                    if (result != TRIANGLE_SEPARATE) return result;
                }
            }
            return TRIANGLE_SEPARATE;
        }
        if (node.left != -1)
        {
            const auto result = intersect_node(view, triangleIdx, node.left, queryMin, queryMax);
            if (result != TRIANGLE_SEPARATE) return result;
        }
        if (node.right != -1)
            return intersect_node(view, triangleIdx, node.right, queryMin, queryMax);
        return TRIANGLE_SEPARATE;
    }

    triangle_intersection_result bvh_intersect(const BVHView &view, const vec3i &triangleIdx) noexcept
    {
        assert(!view.nodes.empty());
        // The query bounds do not depend on the node visited.
        vec3d tri_aabbMin = {1e10, 1e10, 1e10};
        vec3d tri_aabbMax = {-1e10, -1e10, -1e10};
        for (int j = 0; j < 3; j++)
            for (int i = 0; i < 3; i++)
            {
                tri_aabbMin[i] = min(tri_aabbMin[i], view.points[triangleIdx[j]][i]);
                tri_aabbMax[i] = max(tri_aabbMax[i], view.points[triangleIdx[j]][i]);
            }
        return intersect_node(view, triangleIdx, 0, tri_aabbMin, tri_aabbMax);
    }

    bool BVH::IntersectBVH(const vec3i &triangleIdx)
    {
        switch (bvh_intersect(view(), triangleIdx))
        {
        case TRIANGLE_INTERSECTS: return true;
        case TRIANGLE_NO_NORMALS: throw std::logic_error("unexpected code path was hit");
        case TRIANGLE_UNRESOLVED_COPLANAR:
            throw std::logic_error("triangles are coplanar (!?). This is an ERROR, as this case should have been dealt with by the caller");
        case TRIANGLE_SEPARATE: return false;
        }
        return false;
    }
}
