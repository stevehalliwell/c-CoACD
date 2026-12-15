#include "deps_buffers.h"
#include "deps_nanoflann_cloud.h"
#include "nanoflann.hpp"
#include "shape.h"

#include <bit>
#include <memory>
#include <memory_resource>

struct deps_score_workspace
{
    coacd::PointCloud<double> first, second;
    std::unique_ptr<std::byte[]> buffer;
    std::size_t capacity = 0;
    std::size_t needed = 0;

    std::pmr::monotonic_buffer_resource begin()
    {
        // Grow only between queries. The arena owns overflow until both trees are gone.
        const auto target = std::max<std::size_t>(64 * 1024, needed);
        if (target > capacity)
        {
            constexpr auto max_power = std::size_t(1) << (std::numeric_limits<std::size_t>::digits - 1);
            const auto next = target <= max_power ? std::bit_ceil(target) : target;
            buffer = std::make_unique_for_overwrite<std::byte[]>(next);
            capacity = next;
        }
        return std::pmr::monotonic_buffer_resource(buffer.get(), capacity, std::pmr::new_delete_resource());
    }

    void record(std::size_t bytes) { needed = std::max(needed, bytes); }
};

extern "C" deps_status deps_score_workspace_create(deps_score_workspace **out)
{
    return coacd::deps_detail::status([&] {
        *out = new deps_score_workspace{};
        return DEPS_OK;
    });
}

extern "C" void deps_score_workspace_destroy(deps_score_workspace *workspace)
{
    delete workspace;
}

namespace coacd
{
    using namespace nanoflann;

    static double dist_point2point(const vec3d &pt, const vec3d &p)
    {
        return sqrt(pow(pt[0] - p[0], 2) + pow(pt[1] - p[1], 2) + pow(pt[2] - p[2], 2));
    }

    static double dist_point2segment(const vec3d &pt, const vec3d &s0, const vec3d &s1)
    {
        // first we build a 3d triangle the compute the height, pt as the top point
        vec3d BA, BC;
        BA[0] = pt[0] - s1[0];
        BA[1] = pt[1] - s1[1];
        BA[2] = pt[2] - s1[2];
        BC[0] = s0[0] - s1[0];
        BC[1] = s0[1] - s1[1];
        BC[2] = s0[2] - s1[2];

        // we calculate the projected vector along the segment
        double proj_dist = (BA[0] * BC[0] + BA[1] * BC[1] + BA[2] * BC[2]) / (sqrt(pow(BC[0], 2) + pow(BC[1], 2) + pow(BC[2], 2)));

        // we should make sure the projected point is within the segment, otherwise not consider it
        // if projected distance is negative or bigger than BC, it is out
        double valAB = sqrt(pow(BA[0], 2) + pow(BA[1], 2) + pow(BA[2], 2));
        double valBC = sqrt(pow(BC[0], 2) + pow(BC[1], 2) + pow(BC[2], 2));
        if (proj_dist < 0 || proj_dist > valBC)
            return INF;
        return sqrt(pow(valAB, 2) - pow(proj_dist, 2));
    }

    static double dist_point2triangle(const vec3d &pt, const vec3d &tri_pt0, const vec3d &tri_pt1, const vec3d &tri_pt2)
    {
        // calculate the funciton of the plane, n = (a, b, c)
        double _a = (tri_pt1[1] - tri_pt0[1]) * (tri_pt2[2] - tri_pt0[2]) - (tri_pt1[2] - tri_pt0[2]) * (tri_pt2[1] - tri_pt0[1]);
        double _b = (tri_pt1[2] - tri_pt0[2]) * (tri_pt2[0] - tri_pt0[0]) - (tri_pt1[0] - tri_pt0[0]) * (tri_pt2[2] - tri_pt0[2]);
        double _c = (tri_pt1[0] - tri_pt0[0]) * (tri_pt2[1] - tri_pt0[1]) - (tri_pt1[1] - tri_pt0[1]) * (tri_pt2[0] - tri_pt0[0]);
        double a = _a / sqrt(pow(_a, 2) + pow(_b, 2) + pow(_c, 2));
        double b = _b / sqrt(pow(_a, 2) + pow(_b, 2) + pow(_c, 2));
        double c = _c / sqrt(pow(_a, 2) + pow(_b, 2) + pow(_c, 2));
        double d = 0 - (a * tri_pt0[0] + b * tri_pt0[1] + c * tri_pt0[2]);

        // distance can be calculated directly using the function, then we get the projected point as well
        double dist = fabs(a * pt[0] + b * pt[1] + c * pt[2] + d) / sqrt(pow(a, 2) + pow(b, 2) + pow(c, 2));
        vec3d proj_pt;
        Plane p = Plane(a, b, c, d);
        short side = p.Side(pt, 1e-8);
        if (side == 1)
        {
            proj_pt[0] = pt[0] - a * dist;
            proj_pt[1] = pt[1] - b * dist;
            proj_pt[2] = pt[2] - c * dist;
        }
        else if (side == -1)
        {
            proj_pt[0] = pt[0] + a * dist;
            proj_pt[1] = pt[1] + b * dist;
            proj_pt[2] = pt[2] + c * dist;
        }
        else
        {
            proj_pt = pt;
        }

        // judge if the projected point is within the triangle
        // we calculate the cross product of each edge and the line with the point, to see if the results are all along the normal direction
        const vec3d normal{a, b, c};
        vec3d AB, BC, CA, AP, BP, CP;
        AB[0] = tri_pt1[0] - tri_pt0[0];
        AB[1] = tri_pt1[1] - tri_pt0[1];
        AB[2] = tri_pt1[2] - tri_pt0[2];
        BC[0] = tri_pt2[0] - tri_pt1[0];
        BC[1] = tri_pt2[1] - tri_pt1[1];
        BC[2] = tri_pt2[2] - tri_pt1[2];
        CA[0] = tri_pt0[0] - tri_pt2[0];
        CA[1] = tri_pt0[1] - tri_pt2[1];
        CA[2] = tri_pt0[2] - tri_pt2[2];
        AP[0] = proj_pt[0] - tri_pt0[0];
        AP[1] = proj_pt[1] - tri_pt0[1];
        AP[2] = proj_pt[2] - tri_pt0[2];
        BP[0] = proj_pt[0] - tri_pt1[0];
        BP[1] = proj_pt[1] - tri_pt1[1];
        BP[2] = proj_pt[2] - tri_pt1[2];
        CP[0] = proj_pt[0] - tri_pt2[0];
        CP[1] = proj_pt[1] - tri_pt2[1];
        CP[2] = proj_pt[2] - tri_pt2[2];

        vec3d AB_AP = CrossProduct(AB, AP);
        vec3d BC_BP = CrossProduct(BC, BP);
        vec3d CA_CP = CrossProduct(CA, CP);

        // if all the cross product are parallel with normal, then the projected point is within the triangle
        // else, we should calculate the shortest distance to three edges
        if (SameVectorDirection(AB_AP, normal) && SameVectorDirection(BC_BP, normal) && SameVectorDirection(CA_CP, normal))
        {
            return dist;
        }
        else // if not within the triangle, we calculate the distance to 3 edges and 3 points and use the min
        {
            double dist_pt2AB = dist_point2segment(pt, tri_pt0, tri_pt1);
            double dist_pt2BC = dist_point2segment(pt, tri_pt1, tri_pt2);
            double dist_pt2CA = dist_point2segment(pt, tri_pt2, tri_pt0);
            double dist_pt2A = dist_point2point(pt, tri_pt0);
            double dist_pt2B = dist_point2point(pt, tri_pt1);
            double dist_pt2C = dist_point2point(pt, tri_pt2);

            return min(min(min(dist_pt2AB, dist_pt2BC), dist_pt2CA),
                       min(min(dist_pt2A, dist_pt2B), dist_pt2C));
        }
    }

    using ScoreTree = KDTreeSingleIndexAdaptor<L2_Simple_Adaptor<double, PointCloud<double>>, PointCloud<double>,
                                                3, std::size_t, std::pmr::polymorphic_allocator<std::size_t>>;

    static std::size_t TreeBackingBytes(const ScoreTree &tree)
    {
        const auto indices = tree.vind.capacity() * sizeof(std::size_t);
        // Round the array footprint up to the following node block's alignment.
        const auto aligned = (indices + WORDSIZE - 1) & ~(WORDSIZE - 1);
        return aligned + tree.pool.allocatedMemory;
    }

    static void LoadCloud(PointCloud<double> &cloud, deps_rows xyz)
    {
        cloud.pts.resize(xyz.count);
        for (size_t i = 0; i < xyz.count; ++i)
        {
            const double *p = deps_detail::row<double>(xyz, i);
            cloud.pts[i] = {p[0], p[1], p[2]};
        }
    }

    static double FacePass(deps_rows queries, const ScoreTree &tree, deps_mesh_view mesh,
                           const int *faces, double cmax)
    {
        using namespace deps_detail;
        constexpr double sample_fallback = 10;
        constexpr size_t neighbor_count = 10;
        for (size_t i = 0; i < queries.count; ++i)
        {
            size_t ret_index[neighbor_count]{};
            double out_dist_sqr[neighbor_count]{};
            const size_t num_results = tree.knnSearch(row<double>(queries, i), neighbor_count, ret_index, out_dist_sqr);
            const auto query = read<double, 3>(queries, i);
            const double prune_at = min(cmax, sample_fallback);
            double cmin = INF;
            for (size_t j = 0; j < num_results; ++j)
            {
                const int *face = row<int>(mesh.triangles, faces[ret_index[j]]);
                const double distance = dist_point2triangle(query, read<double, 3>(mesh.points, face[0]),
                                                                   read<double, 3>(mesh.points, face[1]),
                                                                   read<double, 3>(mesh.points, face[2]));
                if (distance < cmin)
                {
                    cmin = distance;
                    if (cmin < 1e-14 || cmin <= prune_at) break;
                }
            }
            if (cmin > sample_fallback) cmin = sqrt(out_dist_sqr[0]);
            if (cmin > cmax && INF > cmin) cmax = cmin;
        }
        return cmax;
    }
}

extern "C" deps_status deps_min_point_distance(deps_rows a, deps_rows b, deps_score_workspace *workspace,
                                               double *distance)
{
    using namespace coacd;
    using namespace coacd::deps_detail;
    return status([&] {
        if (!workspace)
        {
            deps_score_workspace local;
            return deps_min_point_distance(a, b, &local, distance);
        }
        LoadCloud(workspace->second, b);
        auto arena = workspace->begin();
        ScoreTree tree(3, workspace->second, KDTreeSingleIndexAdaptorParams(10), &arena);
        tree.pool.borrow_blocks(arena);
        tree.buildIndex();
        workspace->record(TreeBackingBytes(tree));

        double d = INF;
        for (size_t i = 0; i < a.count; ++i)
        {
            size_t id = 0;
            double squared = 0;
            tree.knnSearch(row<double>(a, i), 1, &id, &squared);
            d = min(d, sqrt(squared));
        }
        *distance = d;
        return DEPS_OK;
    });
}

extern "C" deps_status deps_sampled_face_distance(deps_mesh_view a, deps_sample_view samples_a,
                                                  deps_mesh_view b, deps_sample_view samples_b,
                                                  deps_score_workspace *workspace, double *distance)
{
    using namespace coacd;
    using namespace coacd::deps_detail;
    return status([&] {
        if (!samples_a.points.count || !samples_b.points.count)
        {
            *distance = INF;
            return DEPS_OK;
        }
        if (!workspace)
        {
            deps_score_workspace local;
            return deps_sampled_face_distance(a, samples_a, b, samples_b, &local, distance);
        }
        LoadCloud(workspace->first, samples_a.points);
        LoadCloud(workspace->second, samples_b.points);
        auto arena = workspace->begin();
        ScoreTree index_a(3, workspace->first, KDTreeSingleIndexAdaptorParams(10), &arena);
        ScoreTree index_b(3, workspace->second, KDTreeSingleIndexAdaptorParams(10), &arena);
        index_a.pool.borrow_blocks(arena);
        index_b.pool.borrow_blocks(arena);
        index_a.buildIndex();
        index_b.buildIndex();
        workspace->record(TreeBackingBytes(index_a) + TreeBackingBytes(index_b));

        // Keep the first direction's maximum as the second direction's lower bound.
        const double cmax = FacePass(samples_b.points, index_a, a, samples_a.faces, 0);
        *distance = FacePass(samples_a.points, index_b, b, samples_b.faces, cmax);
        return DEPS_OK;
    });
}
