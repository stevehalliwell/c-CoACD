#include "process.h"

#include <cmath>
#include <vector>

namespace coacd
{
    static bool ComputeOverlapFace(Model &convex1, Model &convex2, Plane &plane)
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

    void ExtrudeCH(Model &ch, Plane overlap_plane, Params &params, HullScratch &hull, double margin)
    {
        vec3d normal = {overlap_plane.a, overlap_plane.b, overlap_plane.c};

        // decide the extrude direction by other points of the ch
        int side = 0;
        for (int i = 0; i < (int)ch.points.size(); i++)
        {
            vec3d p = ch.points[i];
            side += overlap_plane.Side(p, 1e-4);
        }
        side = side > 0 ? 1 : -1;

        for (int i = 0; i < (int)ch.points.size(); i++)
        {
            if (overlap_plane.Side(ch.points[i], 1e-4) == 0)
                ch.points[i] = {ch.points[i][0] - side * margin * normal[0],
                                ch.points[i][1] - side * margin * normal[1],
                                ch.points[i][2] - side * margin * normal[2]};
        }

        Model tmp;
        ch.ComputeAPX(tmp, params.apx_mode, hull);
        ch = tmp;
    }

    void ExtrudeConvexHulls(vector<Model> &cvxs, Params &params, HullScratch &hull, double eps)
    {
        logger::info(" - Extrude Convex Hulls");
        for (int i = 0; i < (int)cvxs.size(); i++)
        {
            for (int j = 0; j < (int)cvxs.size(); j++)
            {
                Model convex1 = cvxs[i], convex2 = cvxs[j];
                Plane overlap_plane;

                double dist = MeshDist(convex1, convex2);
                bool flag = ComputeOverlapFace(convex1, convex2, overlap_plane);

                // only extrude the convex hulls along the normal of overlap plane
                if (dist < eps && flag)
                {
                    ExtrudeCH(convex1, overlap_plane, params, hull, params.extrude_margin);
                    cvxs[i] = convex1;
                    ExtrudeCH(convex2, overlap_plane, params, hull, params.extrude_margin);
                    cvxs[j] = convex2;
                }
            }
        }
    }
}
