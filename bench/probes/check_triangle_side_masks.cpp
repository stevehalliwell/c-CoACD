// Compile against the experiment 66 CDT overlay. Compare after *each* constraint,
// before the next insert can hide a stale bit or repair a neighbor link.
#include "CDT.h"
#include <bit>
#include <cstdint>
#include <cstdio>
#include <random>

int main() {
    using namespace CDT;
    std::mt19937 rng(76491);
    unsigned checks = 0, splitVertices = 0, rejected = 0;
    for (unsigned trial = 0; trial < 64; ++trial) {
        std::vector<V2d<double>> points{{0,0},{8,0},{8,8},{0,8}};
        if (trial % 2) points.emplace_back(4,0); // constraint passing through a vertex
        for (int i=0; i<12; ++i) points.emplace_back((rng()%100000+1)*0.000079, (rng()%100000+1)*0.000079);
        Triangulation<double> ref(detail::defaults::vertexInsertionOrder,IntersectingConstraintEdges::TryResolve,5e-17);
        auto mask = ref;
        ref.insertVertices(points); mask.insertVertices(points); mask.enableSideMasks();
        std::vector<Edge> edges{{0,1},{1,0},{0,2},{0,2},{1,3},{2,3}};
        for (int i=0; i<10; ++i) edges.emplace_back(rng()%points.size(), rng()%points.size());
        for (const auto& e : edges) {
            const std::vector<Edge> one{e};
            auto insert = [&](auto& cdt) -> std::string {
                try { cdt.insertEdges(one); return {}; }
                catch (const CDT::Error& error) { return error.what(); }
            };
            const auto referenceError=insert(ref), maskError=insert(mask);
            if (referenceError!=maskError) return 6;
            if (!referenceError.empty()) { ++rejected; break; }
            if (ref.vertices.size()!=mask.vertices.size() || ref.triangles.size()!=mask.triangles.size() ||
                ref.overlapCount!=mask.overlapCount || ref.pieceToOriginals!=mask.pieceToOriginals ||
                !mask.fixedEdges.empty() || mask.sideMasks.size()!=mask.triangles.size()) return 1;
            for (size_t i=0; i<ref.vertices.size(); ++i) {
                const auto a=ref.vertices[i], b=mask.vertices[i];
                if (std::bit_cast<std::uint64_t>(a.x)!=std::bit_cast<std::uint64_t>(b.x) ||
                    std::bit_cast<std::uint64_t>(a.y)!=std::bit_cast<std::uint64_t>(b.y)) return 2;
            }
            EdgeUSet seen;
            for (size_t i=0; i<ref.triangles.size(); ++i) {
                const auto& a=ref.triangles[i]; const auto& b=mask.triangles[i];
                if (a.vertices!=b.vertices || a.neighbors!=b.neighbors) return 3;
                for (Index j=0; j<3; ++j) {
                    Edge key(a.vertices[j], a.vertices[ccw(j)]);
                    const bool bit=mask.sideMasks[i] & (1u<<j);
                    if (bit!=bool(ref.fixedEdges.count(key))) return 4;
                    if (bit) seen.insert(key);
                }
            }
            if (seen!=ref.fixedEdges) return 5;
            ++checks;
        }
        splitVertices += ref.vertices.size()-points.size()-nSuperTriangleVertices;
    }
    std::printf("%u exact insertion states, %u new intersection vertices, %u matching rejections\n",checks,splitVertices,rejected);
    return splitVertices==0;
}
