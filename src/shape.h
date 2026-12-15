#pragma once

#include <algorithm>
#include <fstream>
#include <iomanip>
#include <iostream>
#include <sstream>
#include <stdio.h>
#include <string.h>
#include <string>
#include <vector>
#include <cstdlib>
#include <time.h>
#include <assert.h>
#include <math.h>

#include <stack>
#include <unordered_map>
#include <unordered_set>
#include <utility>
#include <array>
#include <limits>

using std::vector;
using std::array;
using std::min;
using std::max;
using std::string;
using std::pair;
using std::make_pair;
using std::ofstream;
using std::runtime_error;

namespace coacd
{

    using vec3d = std::array<double, 3>;
    using vec3i = std::array<int, 3>;
    constexpr double INF = std::numeric_limits<double>::max();

    class Plane
    {
    public:
        double a{}, b{}, c{}, d{};
        bool pFlag = false;       // whether three point form exists
        vec3d p0{}, p1{}, p2{}; // three point form
        short CutSide(vec3d p0, vec3d p1, vec3d p2, Plane plane);
        short Side(vec3d p, double eps = 1e-6);
        bool IntersectSegment(vec3d p1, vec3d p2, vec3d &pi, double eps = 1e-6);
        Plane();
        Plane(double _a, double _b, double _c, double _d)
        {
            a = _a;
            b = _b;
            c = _c;
            d = _d;
            pFlag = false;
        }
    };

    bool SamePointDetect(vec3d p0, vec3d p1, float eps=1e-5);
    bool SameVectorDirection(vec3d v, vec3d w);
    vec3d CrossProduct(vec3d v, vec3d w);
    vec3d CalFaceNormal(vec3d p1, vec3d p2, vec3d p3);
    double Area(vec3d p0, vec3d p1, vec3d p2);
    double Volume(vec3d p1, vec3d p2, vec3d p3);
    void Diagonalize(const array<array<double, 3>, 3>& A, array<array<double, 3>, 3>& Q, array<array<double, 3>, 3>& D);

    inline bool SameVectorDirection(vec3d v, vec3d w)
    {
        if (v[0] * w[0] + v[1] * w[1] + v[2] * w[2] > 0)
            return true;
        return false;
    }

    inline vec3d CrossProduct(vec3d v, vec3d w)
    {
        vec3d res;
        res[0] = v[1] * w[2] - v[2] * w[1];
        res[1] = v[2] * w[0] - v[0] * w[2];
        res[2] = v[0] * w[1] - v[1] * w[0];

        return res;
    }

    inline short Plane::CutSide(vec3d p0, vec3d p1, vec3d p2, Plane plane)
    {
        vec3d normal = CalFaceNormal(p0, p1, p2);
        if (normal[0] * plane.a > 0 || normal[1] * plane.b > 0 || normal[2] * plane.c > 0)
            return -1;
        return 1;
    }

    inline short Plane::Side(vec3d p, double eps)
    {
        double res = p[0] * a + p[1] * b + p[2] * c + d;
        if (res > eps)
            return 1;
        else if (res < -1 * eps)
            return -1;
        return 0;
    }

    inline bool Plane::IntersectSegment(vec3d p1, vec3d p2, vec3d &pi, double eps)
    {
        pi[0] = (p1[0] * b * p2[1] + p1[0] * c * p2[2] + p1[0] * d - p2[0] * b * p1[1] - p2[0] * c * p1[2] - p2[0] * d) / (a * p2[0] - a * p1[0] + b * p2[1] - b * p1[1] + c * p2[2] - c * p1[2]);
        pi[1] = (a * p2[0] * p1[1] + c * p1[1] * p2[2] + p1[1] * d - a * p1[0] * p2[1] - c * p1[2] * p2[1] - p2[1] * d) / (a * p2[0] - a * p1[0] + b * p2[1] - b * p1[1] + c * p2[2] - c * p1[2]);
        pi[2] = (a * p2[0] * p1[2] + b * p2[1] * p1[2] + p1[2] * d - a * p1[0] * p2[2] - b * p1[1] * p2[2] - p2[2] * d) / (a * p2[0] - a * p1[0] + b * p2[1] - b * p1[1] + c * p2[2] - c * p1[2]);

        if (min(p1[0] - eps, p2[0] - eps) <= pi[0] && pi[0] <= max(p1[0] + eps, p2[0] + eps) &&
            min(p1[1] - eps, p2[1] - eps) <= pi[1] && pi[1] <= max(p1[1] + eps, p2[1] + eps) &&
            min(p1[2] - eps, p2[2] - eps) <= pi[2] && pi[2] <= max(p1[2] + eps, p2[2] + eps))
            return true;
        return false;
    }
}
