// Experiment 59. Test membership near the certificate boundary against the actual
// KD traversal and an independent exhaustive rank (including ties). No solver link.
#include "merge_knn_witness.h"
#include "../../src/deps_nanoflann_cloud.h"
#include "../../src/nanoflann.hpp"
#include <random>

using namespace coacd;
using namespace merge_witness;
using Cloud = PointCloud<double>;
using Tree = nanoflann::KDTreeSingleIndexAdaptor<nanoflann::L2_Simple_Adaptor<double,Cloud>,Cloud,3,std::size_t>;

int main() {
    struct Scale { double center, extent; };
    std::mt19937 rng(59);
    std::uniform_real_distribution<double> unit(-1.,1.);
    std::size_t anchors=0, disabled=0, accepted=0, refused=0;
    for (Scale s : {Scale{0,1}, {0,0x1p-520}, {0,0x1p-40}, {0,0x1p440}, {0x1p38,1}, {0x1p48,1}}) {
        for (int shape=0; shape<3; ++shape) {
            Cloud cloud;
            for (int i=0;i<512;++i) {
                // Random duplicates; nearly equal-radius shells; highly skewed line clusters.
                vec3d v{unit(rng),unit(rng),unit(rng)};
                if (shape==1) { v={}; v[i%3]=(i%2 ? -1. : 1.)*(1.+(i%8)*0x1p-51); }
                if (shape==2) { v={std::ldexp(1., -(i%480)),0.,0.}; v[1]=v[0]*0x1p-32; }
                if (i%9==1) cloud.pts.push_back(cloud.pts.back());
                else cloud.pts.push_back({s.center+s.extent*v[0],s.center+s.extent*v[1],s.center+s.extent*v[2]});
            }
            for (int leaf : {1,10,32}) {
                Tree tree(3,cloud,nanoflann::KDTreeSingleIndexAdaptorParams(leaf)); tree.buildIndex();
                for (int i=0;i<192;++i) {
                    const auto &p=cloud.pts[rng()%cloud.pts.size()];
                    vec3d q{p.x,p.y,p.z};
                    if (i%3) for (double &x:q) x+=s.extent*unit(rng)*(i%3==1 ? .001 : 3.);
                    size_t index[10]{}; double d2[10]{};
                    auto n=tree.knnSearch(q.data(),10,index,d2);
                    Anchor anchor{}; Counts counter{};
                    remember(anchor,q,index,d2,n,counter); ++anchors;
                    if (!(anchor.radius2>0)) { ++disabled; continue; }
                    const double r=std::sqrt(anchor.radius2);
                    for (int axis=0;axis<3;++axis) for (int sign : {-1,1}) {
                        // Round the *query coordinate* around the predicted boundary.
                        const double edge=q[axis]+sign*r;
                        for (double x : {q[axis], q[axis]+sign*r*.5, std::nextafter(edge,q[axis]),
                                         edge,std::nextafter(edge,sign*std::numeric_limits<double>::infinity())}) {
                            vec3d probe=q; probe[axis]=x;
                            if (!predicts(anchor,probe,1.,counter,[](size_t){return 0.;})) { ++refused; continue; }
                            ++accepted; n=tree.knnSearch(probe.data(),10,index,d2);
                            if (std::find(index,index+n,anchor.nearest)==index+n) return 1;
                            auto distance=tree.distance.evalMetric(probe.data(),anchor.nearest,3);
                            size_t at_least_as_close=0;
                            for (size_t j=0;j<cloud.pts.size();++j)
                                at_least_as_close+=tree.distance.evalMetric(probe.data(),j,3)<=distance;
                            if (at_least_as_close>10) return 2;
                        }
                    }
                }
            }
        }
    }
    std::printf("anchors %zu; disabled %zu; certified %zu; outside radius %zu\n",anchors,disabled,accepted,refused);
    return !disabled || !accepted || !refused;
}
