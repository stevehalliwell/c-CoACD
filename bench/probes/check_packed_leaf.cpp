// Build in the experiment 61 overlay so the KD tree calls scan_leaf.
#include "packed_leaf_metric.h"
#include <array>
#include <cstdio>
#include <random>

int main() {
    using namespace coacd;
    using Cloud=PointCloud<double>;
    using Scalar=nanoflann::KDTreeSingleIndexAdaptor<nanoflann::L2_Simple_Adaptor<double,Cloud>,Cloud,3>;
    using Packed=nanoflann::KDTreeSingleIndexAdaptor<PackedLeafMetric,Cloud,3>;
    std::mt19937 rng(61);
    std::uniform_real_distribution<double> unit(-1,1);
    size_t tested=0;
    for (int n:{1,3,4,5,9,10,11,31,239,4096}) for (int leaf:{3,4,5,8,10,16,32}) {
        Cloud cloud;
        for (int i=0;i<n;++i) {
            if (i%5==1) cloud.pts.push_back(cloud.pts.back());
            else if (i%9==0) cloud.pts.push_back({double((i%3)-1),double(i%2),-0.});
            else cloud.pts.push_back({unit(rng),unit(rng),unit(rng)});
        }
        Scalar ref(3,cloud,nanoflann::KDTreeSingleIndexAdaptorParams(leaf));
        Packed opt(3,cloud,nanoflann::KDTreeSingleIndexAdaptorParams(leaf));
        ref.buildIndex(); opt.buildIndex(); std::vector<double> backing;
        opt.distance.pack(opt.vind,backing);
        for (size_t k:{1,3,10}) for (int i=0;i<400;++i) {
            const auto &p=cloud.pts[rng()%n];
            vec3d q{i%3 ? unit(rng) : p.x,i%3 ? unit(rng) : p.y,i%3 ? unit(rng) : p.z};
            std::array<size_t,10> ri{},oi{}; std::array<double,10> rd{},od{};
            auto r=ref.knnSearch(q.data(),k,ri.data(),rd.data()),o=opt.knnSearch(q.data(),k,oi.data(),od.data());
            if (r!=o) return 1;
            for (size_t j=0;j<r;++j) if (ri[j]!=oi[j] || std::bit_cast<uint64_t>(rd[j])!=std::bit_cast<uint64_t>(od[j])) {
                std::fprintf(stderr,"n=%d leaf=%d k=%zu query=%d neighbor=%zu: id %zu/%zu d2 %a/%a\n",n,leaf,k,i,j,ri[j],oi[j],rd[j],od[j]);return 2;
            }
            ++tested;
        }
    }
    std::printf("%zu ordered KNN queries bit-exact\n",tested);
}
