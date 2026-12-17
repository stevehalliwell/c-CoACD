#include "process.h"

#include <algorithm>
#include <cmath>
#include <vector>

namespace coacd
{
    static double EdgeLength(const vec3d &a, const vec3d &b)
    {
        return sqrt(pow(a[0] - b[0], 2) + pow(a[1] - b[1], 2) + pow(a[2] - b[2], 2));
    }

    void DecimateCH(Model &ch, int tgt_pts, const std::string &apx_mode, HullScratch &hull)
    {
        if (tgt_pts >= (int)ch.points.size())
            return;

        vector<int> rm_pt_idxs;
        int n_pts = (int)ch.points.size();
        int tgt_n = min(tgt_pts, (int)ch.points.size());

        // compute edges
        vector<pair<double, pair<int, int>>> edge_costs;
        for (int i = 0; i < (int)ch.triangles.size(); i++)
        {
            for (int j = 0; j < 3; j++)
                if (ch.triangles[i][j] > ch.triangles[i][(j + 1) % 3])
                {
                    double cost = EdgeLength(ch.points[ch.triangles[i][j]], ch.points[ch.triangles[i][(j + 1) % 3]]);

                    edge_costs.push_back({cost, {ch.triangles[i][j], ch.triangles[i][(j + 1) % 3]}});
                }
        }

        while (n_pts > tgt_n)
        {
            // sort the points by the cost
            sort(edge_costs.begin(), edge_costs.end());

            // remove the edge with the smallest cost
            pair<int, int> edge = edge_costs[0].second;
            vec3d new_pt = {0.5 * (ch.points[edge.first][0] + ch.points[edge.second][0]),
                            0.5 * (ch.points[edge.first][1] + ch.points[edge.second][1]),
                            0.5 * (ch.points[edge.first][2] + ch.points[edge.second][2])};

            rm_pt_idxs.push_back(edge.first);
            rm_pt_idxs.push_back(edge.second);

            ch.points.push_back(new_pt);
            n_pts -= 1;
            edge_costs[0].first = INF;

            // update the neighboring edge costs
            int new_pt_idx = ch.points.size() - 1;
            for (int i = 0; i < (int)edge_costs.size(); i++)
            {
                if (edge_costs[i].second.first == edge.first && edge_costs[i].second.second == edge.second)
                    edge_costs[i].first = INF;
                else if (edge_costs[i].second.first == edge.first || edge_costs[i].second.first == edge.second)
                {
                    edge_costs[i].first = EdgeLength(ch.points[new_pt_idx], ch.points[edge_costs[i].second.second]);
                    edge_costs[i].second.first = new_pt_idx;
                }
                else if (edge_costs[i].second.second == edge.first || edge_costs[i].second.second == edge.second)
                {
                    edge_costs[i].first = EdgeLength(ch.points[edge_costs[i].second.first], ch.points[new_pt_idx]);
                    edge_costs[i].second.second = edge_costs[i].second.first;
                    edge_costs[i].second.first = new_pt_idx; // larger idx should be the first!
                }
            }
        }

        // remove the points and add new points
        Model new_ch;
        for (int i = 0; i < (int)ch.points.size(); i++)
        {
            if (find(rm_pt_idxs.begin(), rm_pt_idxs.end(), i) == rm_pt_idxs.end())
                new_ch.points.push_back(ch.points[i]);
        }

        new_ch.ComputeAPX(ch, apx_mode, hull);
    }

    void DecimateConvexHulls(vector<Model> &cvxs, Params &params, HullScratch &hull)
    {
        logger::info(" - Simplify Convex Hulls");
        for (int i = 0; i < (int)cvxs.size(); i++)
        {
            DecimateCH(cvxs[i], params.max_ch_vertex, params.apx_mode, hull);
        }
    }
}
