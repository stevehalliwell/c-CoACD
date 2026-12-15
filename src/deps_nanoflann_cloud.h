#pragma once

#include <cstddef>
#include <vector>

namespace coacd
{
    // Private dataset adaptor shared with the direct nanoflann probes.
    template <typename T>
    struct PointCloud
    {
        struct Point { T x, y, z; };
        std::vector<Point> pts;

        std::size_t kdtree_get_point_count() const { return pts.size(); }

        T kdtree_get_pt(std::size_t idx, std::size_t dim) const
        {
            if (dim == 0) return pts[idx].x;
            if (dim == 1) return pts[idx].y;
            return pts[idx].z;
        }

        // Use nanoflann's default bounding box scan.
        template <class BBox>
        bool kdtree_get_bbox(BBox &) const { return false; }
    };
}
