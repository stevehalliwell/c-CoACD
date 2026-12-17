#include "process.h"
#include "hull_workspace.h"

#include <array>
#include <cmath>
#include <memory>
#include <span>

namespace coacd
{
    static bool ComputeOverlapFace(const Model &convex1, const Model &convex2, Plane &plane)
    {
        bool flag;
        for (int i = 0; i < (int)convex1.triangles.size(); i++)
        {
            Plane p;
            vec3d p1, p2, p3;
            p1 = convex1.points[convex1.triangles[i][0]];
            p2 = convex1.points[convex1.triangles[i][1]];
            p3 = convex1.points[convex1.triangles[i][2]];
            double a = (p2[1] - p1[1]) * (p3[2] - p1[2]) - (p2[2] - p1[2]) * (p3[1] - p1[1]);
            double b = (p2[2] - p1[2]) * (p3[0] - p1[0]) - (p2[0] - p1[0]) * (p3[2] - p1[2]);
            double c = (p2[0] - p1[0]) * (p3[1] - p1[1]) - (p2[1] - p1[1]) * (p3[0] - p1[0]);
            p.a = a / sqrt(pow(a, 2) + pow(b, 2) + pow(c, 2));
            p.b = b / sqrt(pow(a, 2) + pow(b, 2) + pow(c, 2));
            p.c = c / sqrt(pow(a, 2) + pow(b, 2) + pow(c, 2));
            p.d = 0 - (p.a * p1[0] + p.b * p1[1] + p.c * p1[2]);

            short side1 = 0;
            for (int j = 0; j < (int)convex1.points.size(); j++)
            {
                short s = p.Side(convex1.points[j], 1e-8);
                if (s != 0)
                {
                    side1 = s;
                    flag = 1;
                    break;
                }
            }

            for (int j = 0; j < (int)convex2.points.size(); j++)
            {
                short s = p.Side(convex2.points[j], 1e-8);
                if (!flag || s == side1)
                {
                    flag = 0;
                    break;
                }
            }
            if (flag)
            {
                plane = p;
                return true;
            }
        }
        return false;
    }

    static void OffsetPoints(std::span<vec3d> points, Plane overlap_plane, double margin)
    {
        vec3d normal = {overlap_plane.a, overlap_plane.b, overlap_plane.c};

        // decide the extrude direction by other points of the ch
        int side = 0;
        for (int i = 0; i < (int)points.size(); i++)
        {
            vec3d p = points[i];
            side += overlap_plane.Side(p, 1e-4);
        }
        side = side > 0 ? 1 : -1;

        for (int i = 0; i < (int)points.size(); i++)
        {
            if (overlap_plane.Side(points[i], 1e-4) == 0)
                points[i] = {points[i][0] - side * margin * normal[0],
                             points[i][1] - side * margin * normal[1],
                             points[i][2] - side * margin * normal[2]};
        }
    }

    void ExtrudeCH(Model &ch, Plane overlap_plane, Params &params, HullScratch &hull, double margin)
    {
        OffsetPoints(ch.points, overlap_plane, margin);
        Model tmp;
        ch.ComputeAPX(tmp, params.apx_mode, hull);
        ch = tmp;
    }

    void ExtrudeConvexHulls(vector<Model> &cvxs, Params &params, HullScratch &hull, double eps)
    {
        logger::info(" - Extrude Convex Hulls");
        // Reuse small point storage; a large pair owns its spill only until both writes finish.
        std::array<vec3d, 128> inline_points;
        for (int i = 0; i < (int)cvxs.size(); i++)
        {
            for (int j = 0; j < (int)cvxs.size(); j++)
            {
                Plane overlap_plane;
                double dist = MeshDist(cvxs[i], cvxs[j]);
                bool flag = ComputeOverlapFace(cvxs[i], cvxs[j], overlap_plane);
                if (!(dist < eps && flag)) continue;

                const size_t first_count = cvxs[i].points.size();
                const size_t second_count = cvxs[j].points.size();
                if (second_count > std::numeric_limits<size_t>::max() - first_count) throw std::bad_alloc{};
                const size_t count = first_count + second_count;
                std::unique_ptr<vec3d[]> spill;
                if (count > inline_points.size()) spill = std::make_unique_for_overwrite<vec3d[]>(count);
                std::span<vec3d> rows(spill ? spill.get() : inline_points.data(), count);
                auto first = rows.first(first_count);
                auto second = rows.subspan(first_count);
                // Snapshot both inputs before the first publication, even when i == j.
                std::copy(cvxs[i].points.begin(), cvxs[i].points.end(), first.begin());
                std::copy(cvxs[j].points.begin(), cvxs[j].points.end(), second.begin());

                Model result;
                OffsetPoints(first, overlap_plane, params.extrude_margin);
                ComputeApxPoints(first, result, params.apx_mode, hull);
                cvxs[i] = result;
                OffsetPoints(second, overlap_plane, params.extrude_margin);
                ComputeApxPoints(second, result, params.apx_mode, hull);
                cvxs[j] = result;
            }
        }
    }
}
