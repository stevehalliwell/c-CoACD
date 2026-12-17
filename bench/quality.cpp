#include "quality.h"
#include "bvh.h"

#include <algorithm>
#include <cmath>
#include <limits>
#include <stdexcept>

namespace bench {
namespace {
using Face = std::array<Point, 3>;
constexpr double inf = std::numeric_limits<double>::infinity();
constexpr double plane_epsilon = 1e-9; // Distances here use the source AABB diagonal as unit.

Point add(Point a, Point b) { return {a[0]+b[0], a[1]+b[1], a[2]+b[2]}; }
Point sub(Point a, Point b) { return {a[0]-b[0], a[1]-b[1], a[2]-b[2]}; }
Point mul(Point v, double k) { return {v[0]*k, v[1]*k, v[2]*k}; }
double dot(Point a, Point b) { return a[0]*b[0] + a[1]*b[1] + a[2]*b[2]; }
Point normal(const Face &f) { return coacd::CrossProduct(sub(f[1], f[0]), sub(f[2], f[0])); }
Face face(const coacd::Mesh &m, std::array<int, 3> t) {
    return {m.vertices.at(t[0]), m.vertices.at(t[1]), m.vertices.at(t[2])};
}

double edge_distance2(Point p, Point a, Point b) {
    const auto d = sub(b, a), v = sub(p, a);
    const double dd = dot(d, d);
    const auto delta = dd > 0 ? sub(v, mul(d, std::clamp(dot(v,d) / dd, 0.0, 1.0))) : v;
    return dot(delta, delta);
}

double face_distance2(Point p, const Face &f) {
    const auto n = normal(f);
    const double nn = dot(n, n), height = dot(n, sub(p, f[0]));
    if (nn > 0) {
        const auto projected = sub(p, mul(n, height / nn));
        bool inside = true;
        for (size_t i = 0; i < 3; ++i) {
            const auto a = f[i], b = f[(i+1)%3];
            inside &= dot(coacd::CrossProduct(sub(b,a), sub(projected,a)), n) >= 0;
        }
        if (inside) return height * height / nn;
    }
    return std::min({edge_distance2(p,f[0],f[1]), edge_distance2(p,f[1],f[2]), edge_distance2(p,f[2],f[0])});
}

double box_distance2(Point p, const coacd::BVHNode &node) {
    double result = 0;
    for (size_t i = 0; i < 3; ++i) {
        const double d = std::max({node.aabbMin[i] - p[i], p[i] - node.aabbMax[i], 0.0});
        result += d * d;
    }
    return result;
}

// Traverse only borrowed rows; construction partitions indices without changing geometry.
void nearest(const coacd::BVHView &tree, int id, Point p, double &best) {
    const auto &node = tree.nodes[id];
    if (box_distance2(p, node) >= best) return;
    if (node.numTri > 0) {
        for (int i = node.firstTri; i < node.firstTri + node.numTri; ++i) {
            const auto t = tree.triangles[i];
            const auto v = tree.points;
            best = std::min(best, face_distance2(p, {v[t[0]], v[t[1]], v[t[2]]}));
        }
        return;
    }
    int a = node.left, b = node.right;
    if (box_distance2(p, tree.nodes[b]) < box_distance2(p, tree.nodes[a])) std::swap(a,b);
    nearest(tree, a, p, best);
    nearest(tree, b, p, best);
}

struct Halfspace { Face face; Point outward; };
using Solid = std::vector<Halfspace>;
using Union = std::vector<Solid>;

Union solid_union(const Parts &parts) {
    Union result;
    if (parts.empty()) throw std::runtime_error("no output hulls");
    for (const auto &h : parts) {
        if (h.vertices.size() < 4) throw std::runtime_error("output hull has fewer than four vertices");
        Point center{};
        for (auto p : h.vertices) center = add(center,p);
        center = mul(center, 1.0 / h.vertices.size());
        auto &solid = result.emplace_back();
        for (auto t : h.indices) {
            auto f = face(h,t);
            auto n = normal(f);
            const double len = std::sqrt(dot(n,n));
            if (!(len > 0)) continue;
            if (dot(n, sub(center,f[0])) > 0) n = mul(n,-1);
            solid.push_back({f,mul(n,1/len)});
        }
        if (solid.size() < 4) throw std::runtime_error("output hull has fewer than four usable faces");
    }
    return result;
}

double side(const Halfspace &h, Point p) { return dot(h.outward, sub(p,h.face[0])); }
bool contains(const Solid &solid, Point p) {
    return std::ranges::all_of(solid, [&](const Halfspace &h) { return side(h,p) <= plane_epsilon; });
}

bool intersects(const Solid &solid, const Probe &p) {
    double lo = 0, hi = 1;
    for (const auto &h : solid) {
        const double a = side(h,p.start) - plane_epsilon, b = side(h,p.end) - plane_epsilon;
        if (a > 0 && b > 0) return false;
        if (a > 0) lo = std::max(lo, a/(a-b));
        else if (b > 0) hi = std::min(hi, a/(a-b));
        if (lo > hi) return false;
    }
    return true;
}

struct AreaFace { Face face; double area_end; size_t hull; Point outward; };

void add_area(std::vector<AreaFace> &faces, Face f, size_t hull = 0, Point outward = {}) {
    const auto n = normal(f);
    const double area = std::sqrt(dot(n,n)) * .5;
    if (area > 0) faces.push_back({f,(faces.empty() ? 0 : faces.back().area_end) + area,hull,outward});
}

// Own deterministic stream, independent of the algorithm's RNG and the standard library.
double unit(uint64_t &state) {
    uint64_t z = (state += 0x9e3779b97f4a7c15ULL);
    z = (z ^ (z >> 30)) * 0xbf58476d1ce4e5b9ULL;
    z = (z ^ (z >> 27)) * 0x94d049bb133111ebULL;
    return double((z ^ (z >> 31)) >> 11) * 0x1.0p-53;
}

const AreaFace &pick(const std::vector<AreaFace> &faces, size_t i) {
    const double target = faces.back().area_end * ((i + .5) / sample_count);
    return *std::ranges::lower_bound(faces, target, {}, &AreaFace::area_end);
}

Point sample(const Face &f, uint64_t &state) {
    const double u = std::sqrt(unit(state));
    const double v = unit(state);
    return add(mul(f[0],1-u), add(mul(f[1],u*(1-v)),mul(f[2],u*v)));
}

std::pair<double,double> rms_p95(std::vector<double> &squared) {
    double sum = 0;
    for (double s : squared) sum += s;
    std::ranges::sort(squared);
    const size_t i = (95 * squared.size() + 99) / 100 - 1;
    return {std::sqrt(sum / squared.size()), std::sqrt(squared[i])};
}

coacd::Mesh box(Point lo, Point hi) {
    return {{{lo[0],lo[1],lo[2]},{hi[0],lo[1],lo[2]},{hi[0],hi[1],lo[2]},{lo[0],hi[1],lo[2]},
             {lo[0],lo[1],hi[2]},{hi[0],lo[1],hi[2]},{hi[0],hi[1],hi[2]},{lo[0],hi[1],hi[2]}},
            {{0,2,1},{0,3,2},{4,5,6},{4,6,7},{0,1,5},{0,5,4},
             {1,2,6},{1,6,5},{2,3,7},{2,7,6},{3,0,4},{3,4,7}}};
}
}

bool closed_outward_hulls(const Parts &parts) {
    if (parts.empty()) return false;
    for (const auto &h : parts) {
        if (h.vertices.size() < 4 || h.indices.size() < 4) return false;
        Point center{};
        for (const auto &p : h.vertices) {
            if (!std::ranges::all_of(p, [](double x) { return std::isfinite(x); })) return false;
            center = add(center, mul(p, 1.0 / h.vertices.size()));
        }
        std::vector<std::array<int, 2>> edges;
        edges.reserve(3 * h.indices.size());
        for (const auto &t : h.indices) {
            for (int i = 0; i < 3; ++i) {
                if (t[i] < 0 || static_cast<size_t>(t[i]) >= h.vertices.size()) return false;
                edges.push_back({t[i], t[(i + 1) % 3]});
            }
            const auto f = face(h, t);
            const double interior_side = dot(normal(f), sub(center, f[0]));
            if (!std::isfinite(interior_side) || interior_side >= 0) return false;
        }
        std::ranges::sort(edges);
        if (std::ranges::adjacent_find(edges) != edges.end()) return false;
        for (const auto &edge : edges)
            if (!std::ranges::binary_search(edges, std::array{edge[1], edge[0]})) return false;
    }
    return true;
}

Fit measure_fit(const coacd::Mesh &mesh, const Parts &parts) {
    Point lo = mesh.vertices.at(0), hi = lo;
    for (auto p : mesh.vertices) {
        for (size_t i = 0; i < 3; ++i) {
            lo[i] = std::min(lo[i],p[i]);
            hi[i] = std::max(hi[i],p[i]);
        }
    }
    const auto d = sub(hi,lo);
    const double scale = std::sqrt(dot(d,d));
    if (!(scale > 0) || !std::isfinite(scale)) throw std::runtime_error("invalid source bounds");
    const auto normalize = [&](Point p) { return mul(sub(p,lo),1/scale); };
    std::vector<Point> source;
    source.reserve(mesh.vertices.size());
    for (auto p : mesh.vertices) source.push_back(normalize(p));
    const coacd::BVH tree(source, mesh.indices);
    const coacd::BVHView view = tree.view();
    auto normalized = parts;
    for (auto &h : normalized) for (auto &p : h.vertices) p = normalize(p);
    const auto solids = solid_union(normalized);

    std::vector<AreaFace> source_faces, hull_faces;
    for (auto t : mesh.indices) {
        auto f = face(mesh,t);
        for (auto &p : f) p = normalize(p);
        add_area(source_faces,f);
    }
    for (size_t i = 0; i < solids.size(); ++i)
        for (const auto &h : solids[i]) add_area(hull_faces,h.face,i,h.outward);
    if (source_faces.empty() || hull_faces.empty()) throw std::runtime_error("no surface area to sample");

    std::vector<double> missed, excess;
    missed.reserve(sample_count);
    excess.reserve(sample_count);
    uint64_t source_seed = 0, hull_seed = 1;
    for (size_t i = 0; i < sample_count; ++i) {
        const auto p = sample(pick(source_faces,i).face,source_seed);
        double best = inf;
        for (const auto &solid : solids) {
            if (contains(solid,p)) { best = 0; break; }
            for (const auto &h : solid) best = std::min(best,face_distance2(p,h.face));
        }
        missed.push_back(best);

        const auto &picked = pick(hull_faces,i);
        const auto q = sample(picked.face,hull_seed);
        const auto outer = add(q,mul(picked.outward,8*plane_epsilon));
        bool buried = false;
        for (size_t j = 0; j < solids.size(); ++j)
            if (j != picked.hull && contains(solids[j],outer)) { buried = true; break; }
        if (buried) continue;
        best = inf;
        nearest(view,0,q,best);
        excess.push_back(best);
    }
    if (excess.empty()) throw std::runtime_error("no exposed hull samples");
    const auto [mr, mp] = rms_p95(missed);
    const auto [er, ep] = rms_p95(excess);
    Fit fit{parts.size(),0,excess.size(),mr,mp,er,ep};
    for (const auto &h : parts) fit.vertices += h.vertices.size();
    return fit;
}

std::vector<bool> probe_results(const Parts &parts, std::span<const Probe> probes) {
    if (probes.empty()) return {};
    const auto solids = solid_union(parts);
    std::vector<bool> blocked;
    for (const auto &p : probes)
        blocked.push_back(std::ranges::any_of(solids,[&](const Solid &h) { return intersects(h,p); }));
    return blocked;
}

void check_quality_controls() {
    const Probe probes[] = {{"gap",{0,0,-2},{0,0,2},false},{"solid",{1,0,-2},{1,0,2},true}};
    const Parts good{box({.5,-.5,-.5},{1.5,.5,.5}), box({-1.5,-.5,-.5},{-.5,.5,.5})};
    const Parts filled{box({-1.5,-.5,-.5},{1.5,.5,.5})};
    const Parts missing{good.back()};
    if (probe_results(good,probes) != std::vector<bool>{false,true} ||
        probe_results(filled,probes) != std::vector<bool>{true,true} ||
        probe_results(missing,probes) != std::vector<bool>{false,false})
        throw std::runtime_error("quality probes did not reject filled gap or missing solid");
    const auto identical = measure_fit(good.front(), {good.front()});
    const auto reduced = measure_fit(good.front(), {box({.5,-.5,-.5},{1,.5,.5})});
    if (identical.missed_p95 > 1e-9 || identical.excess_p95 > 1e-9 || reduced.missed_p95 < .1)
        throw std::runtime_error("surface fit controls failed");
}
}
