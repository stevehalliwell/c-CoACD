// Count-only experiment 56. Include from a disposable mcts.cpp via the adjacent patch.
// Calls independent hull workspace; never changes trial geometry, scores, or cut order.
#pragma once
#include "../../src/mcts.h"
#include <chrono>
#include <cstdio>

namespace coacd::preclip_probe {
using Clock = std::chrono::steady_clock;
inline long long elapsed(Clock::time_point t) {
    return std::chrono::duration_cast<std::chrono::nanoseconds>(Clock::now()-t).count();
}
inline double parent_volume(const Model &mesh) {
    double v = 0;
    for (auto t : mesh.triangles) v += Volume(mesh.points[t[0]], mesh.points[t[1]], mesh.points[t[2]]);
    return std::abs(v);
}
// In ideal geometry H+ + H- >= the sum of the two witness hull volumes.
// max(side volume errors) >= (H+ + H- - parent volume)/2.
// The actual solver uses tolerant clipping and float hulls: this is a hypothesis,
// not a certified floating-point lower bound. Compare predictions to reference.
inline double lower_score(double sum, double parent, double k) {
    return std::pow(3 * std::max(0., (sum-parent)*.5) / (4*3.14159265), 1.0/3) * k;
}
struct Scratch { Model subset, hull; QuickHullWorkspace quick; };
inline double witness(const Model &mesh, Plane plane, Scratch &s) {
    // Fixed 14 directions: axis extrema and box diagonals. Exclude on-plane points.
    constexpr int dirs[][3] = {{1,0,0},{-1,0,0},{0,1,0},{0,-1,0},{0,0,1},{0,0,-1},
        {1,1,1},{1,1,-1},{1,-1,1},{1,-1,-1},{-1,1,1},{-1,1,-1},{-1,-1,1},{-1,-1,-1}};
    const vec3d *points[2][14]{};
    double best[2][14]{};
    for (const auto &p : mesh.points) {
        const int side = plane.Side(p);
        if (!side) continue;
        const int half = side > 0;
        for (int d=0; d<14; ++d) {
            const auto &dir = dirs[d];
            const double dot = p[0]*dir[0] + p[1]*dir[1] + p[2]*dir[2];
            if (!points[half][d] || dot > best[half][d]) { best[half][d]=dot; points[half][d]=&p; }
        }
    }
    double sum = 0;
    for (const auto &extrema : points) {
        s.subset.Clear();
        for (auto p : extrema) {
            if (p && std::find(s.subset.points.begin(), s.subset.points.end(), *p) == s.subset.points.end())
                s.subset.points.push_back(*p);
        }
        if (s.subset.points.size() < 4) continue;
        s.subset.ComputeCH(s.hull,s.quick);
        sum += std::abs(MeshVolume(s.hull));
    }
    return sum;
}
// TSV per eligible candidate: incumbent, witness, full-hull diagnostic, reference,
// native-path ns before the existing early-out (if any), witness ns, first-side reject.
inline void record(double incumbent, double prediction, double parent, double k, Model &positive_hull,
                   Model &negative_hull, double reference, long long paid, long long probe, bool early) {
    const double oracle = lower_score(std::abs(MeshVolume(positive_hull)) + std::abs(MeshVolume(negative_hull)),parent,k);
    std::fprintf(stderr,"bound\t%.17g\t%.17g\t%.17g\t%.17g\t%lld\t%lld\t%d\n",
                 incumbent,prediction,oracle,reference,paid,probe,int(early));
}
}
