// Standalone differential check for experiment 57; no solver library needed.
#include "merge_knn_witness.h"
#include "../../src/deps_nanoflann_cloud.h"
#include "../../src/nanoflann.hpp"
#include <random>

int main() {
    using namespace coacd;
    using namespace merge_witness;
    Counts c{};
    Anchor a{};
    std::size_t indices[10]{};
    double d2[10]{};
    const vec3d origin{};
    const auto zero_face = [](std::size_t) { return 0.; };
    remember(a,origin,indices,d2,10,c); // all ten tied
    if (predicts(a,origin,1.,c,zero_face)) return 1;
    d2[9]=4.;
    remember(a,origin,indices,d2,9,c);
    if (predicts(a,origin,1.,c,zero_face)) return 2;
    remember(a,origin,indices,d2,10,c);
    if (predicts(a,origin,std::nextafter(1e-14,0.),c,zero_face) ||
        !predicts(a,origin,1e-14,c,zero_face) || predicts(a,{1.,0.,0.},1.,c,zero_face)) return 3;
    if (predicts(a,origin,12.,c,[](std::size_t){return std::nextafter(10.,11.);}) ||
        predicts(a,origin,1.,c,[](std::size_t){return std::numeric_limits<double>::quiet_NaN();})) return 4;

    std::mt19937 rng(57);
    std::uniform_real_distribution<double> unit(-1.,1.);
    using Cloud = PointCloud<double>;
    using Tree = nanoflann::KDTreeSingleIndexAdaptor<nanoflann::L2_Simple_Adaptor<double,Cloud>,Cloud,3,std::size_t>;
    std::size_t hits=0, tested=0;
    for (const double base : {0., 1e8}) {
        Cloud cloud;
        for (int i=0;i<300;++i) {
            if (i%7==1) cloud.pts.push_back(cloud.pts.back());
            else cloud.pts.push_back({base+unit(rng),base+unit(rng),base+unit(rng)});
        }
        Tree tree(3,cloud,nanoflann::KDTreeSingleIndexAdaptorParams(10));
        tree.buildIndex();
        a={};
        vec3d q{};
        for (int i=0;i<5000;++i) {
            for (double &x:q) x=i%9==0 ? base+unit(rng) : x+.02*unit(rng);
            const bool hit=predicts(a,q,1.,c,zero_face);
            const auto n=tree.knnSearch(q.data(),10,indices,d2);
            if (hit && std::find(indices,indices+n,a.nearest)==indices+n) return 5;
            if (!hit) remember(a,q,indices,d2,n,c);
            hits+=hit; ++tested;
        }
    }
    std::printf("%zu certified members in %zu differential queries\n",hits,tested);
    return hits==0 || hits==tested;
}
