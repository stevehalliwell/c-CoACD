// Compile twice with old/new mcts.cpp on the include path. Compare stdout byte-for-byte.
// Include the implementation here so private refinement helpers need no production API.
#include "mcts.cpp"
#include <bit>
#include <cstdio>

using namespace coacd;
static void emit(double x) { std::printf(" %016llx", (unsigned long long)std::bit_cast<std::uint64_t>(x)); }
static void emit(const Plane &plane)
{
    emit(plane.a); emit(plane.b); emit(plane.c); emit(plane.d);
    std::printf(" %d", int(plane.pFlag));
    for (const auto &point : {plane.p0, plane.p1, plane.p2}) for (double x : point) emit(x);
}

int main()
{
    Model mesh;
    const vec3d ring[] = {{0,0,0},{3,0,0},{3,1,0},{1,1,0},{1,3,0},{0,3,0}};
    for (int z : {0,1}) for (auto point : ring) {
        point[2] = z; mesh.points.push_back(point);
    }
    for (vec3i face : {vec3i{0,1,2}, {0,2,3}, {0,3,4}, {0,4,5}}) {
        mesh.triangles.push_back({face[2],face[1],face[0]});
        mesh.triangles.push_back({face[0]+6,face[1]+6,face[2]+6});
    }
    for (int i=0; i<6; ++i) {
        const int j=(i+1)%6;
        mesh.triangles.push_back({i,j,j+6}); mesh.triangles.push_back({i,j+6,i+6});
    }
    mesh.bbox[1]=mesh.bbox[3]=3; mesh.bbox[5]=1;
    Params params;
    ClipScratch scratch;
    QuickHullWorkspace hull;
    for (int depth=0; depth<=6; ++depth) for (int axis=0; axis<3; ++axis)
        for (double offset : {-1., 0., .25, .5, .9999999, 1., 1.25, 3., 4.}) {
            vector<Plane> path;
            for (int i=0; i<depth; ++i) {
                const int d=(axis+i+1)%3;
                path.emplace_back(d==0,d==1,d==2, -.125*(i+1));
            }
            Plane first(axis==0,axis==1,axis==2,-offset);
            random_engine.seed(1235);
#ifdef COACD_BASELINE_REFINEMENT
            double value;
            clip_by_path(mesh,value,params,first,path,scratch,hull);
#else
            vector<ScoredPart> parts;
            const double value=PathCost(mesh,params.rv_k,first,path,parts,scratch,hull);
#endif
            emit(value); emit(first);
            for (const auto &plane : path) emit(plane);
            TernaryMCTS(mesh,params,first,path,INF,scratch,hull);
            emit(first);
            for (const auto &plane : path) emit(plane);
            std::printf(" %llu\n", (unsigned long long)random_engine());
        }
}
