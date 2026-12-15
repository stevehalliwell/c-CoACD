#pragma once

#include "model_obj.h"
#include <cstddef>
#include <memory>
#include <memory_resource>

namespace coacd
{
    // One per solver worker, allocated on its first clip. No output refers to this storage.
    class ClipScratch
    {
        static constexpr std::size_t Capacity = 2 * 1024 * 1024;
        std::unique_ptr<std::byte[]> buffer;
        friend bool Clip(const Model &, Model &, Model &, Plane &, double &, ClipScratch &);
    };

    bool Clip(const Model &mesh, Model &pos, Model &neg, Plane &plane, double &cut_area, ClipScratch &scratch);

    inline void addPoint(std::pmr::map<int, int> &vertex_map, std::pmr::vector<vec3d> &border, vec3d pt, int id, int &idx)
    {
        if (vertex_map.find(id) == vertex_map.end())
        {
            int flag = -1;
            for (int i = 0; i < (int)border.size(); i++)
            {
                if ((fabs(border[i][0] - pt[0])) < 1e-4 && (fabs(border[i][1] - pt[1])) < 1e-4 && (fabs(border[i][2] - pt[2])) < 1e-4)
                {
                    flag = i;
                    break;
                }
            }
            if (flag == -1)
            {
                vertex_map[id] = idx;
                border.push_back(pt);
                idx++;
            }
            else
                vertex_map[id] = flag;
        }
    }

    inline void addEdgePoint(std::pmr::map<pair<int, int>, int> &edge_map, std::pmr::vector<vec3d> &border, vec3d pt, int id1, int id2, int &idx)
    {
        pair<int, int> edge1 = make_pair(id1, id2);
        pair<int, int> edge2 = make_pair(id2, id1);
        if (edge_map.find(edge1) == edge_map.end() && edge_map.find(edge2) == edge_map.end())
        {
            int flag = -1;
            for (int i = 0; i < (int)border.size(); i++)
            {
                if ((fabs(border[i][0] - pt[0])) < 1e-4 && (fabs(border[i][1] - pt[1])) < 1e-4 && (fabs(border[i][2] - pt[2])) < 1e-4)
                {
                    flag = i;
                    break;
                }
            }
            if (flag == -1)
            {
                edge_map[edge1] = idx;
                edge_map[edge2] = idx;
                border.push_back(pt);
                idx++;
            }
            else
            {
                edge_map[edge1] = flag;
                edge_map[edge2] = flag;
            }
        }
    }

    inline bool FaceOverlap(const std::pmr::map<int, bool> &overlap_map, vec3i triangle)
    {
        int idx0 = triangle[0], idx1 = triangle[1], idx2 = triangle[2];
        if (overlap_map.find(idx0) == overlap_map.end() && overlap_map.find(idx1) == overlap_map.end() &&
            overlap_map.find(idx2) == overlap_map.end())
            return false;
        return true;
    }
}
