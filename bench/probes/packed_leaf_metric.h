// Experiment 61: serial Hausdorff trees only. Build the normal tree first, then
// gather coordinates in its leaf order. Keep point IDs, tie order and scalar tail.
#pragma once
#include <bit>
#include <stdexcept>
#include "../../src/deps_nanoflann_cloud.h"
#include "../../src/nanoflann.hpp"
#include "../../src/shape.h"
#if defined(COACD_LEAF_AVX)
#include <immintrin.h>
#if !defined(__AVX__)
#error COACD_LEAF_AVX needs an AVX CPU target
#endif
#endif

namespace coacd {
struct PackedLeafMetric : nanoflann::L2_Simple_Adaptor<double, PointCloud<double>> {
    using Base = nanoflann::L2_Simple_Adaptor<double, PointCloud<double>>;
    using Base::Base;
    const double *x{}, *y{}, *z{};

    template<class Indices> void pack(const Indices &order, std::vector<double> &storage) {
        const auto n = order.size();
        if (n > storage.max_size()/3) throw std::length_error("leaf coordinates exceed capacity");
        storage.resize(3*n);
        if (!n) { x=y=z=nullptr; return; }
        auto *out=storage.data();
        for (std::size_t i=0;i<n;++i) {
            const auto &p=data_source.pts[order[i]];
            out[i]=p.x; out[n+i]=p.y; out[2*n+i]=p.z;
        }
        x=out; y=out+n; z=out+2*n;
    }

    template<class Result, class Indices>
    bool scan_leaf(Result &result, const double *q, const Indices &order,
                   std::size_t begin, std::size_t end) const {
        const double worst=result.worstDist(); // same snapshot as the original leaf
        auto i=begin;
#if defined(COACD_LEAF_AVX)
        const auto qx=_mm256_set1_pd(q[0]), qy=_mm256_set1_pd(q[1]), qz=_mm256_set1_pd(q[2]);
        for (;end-i>=4;i+=4) {
            const auto dx=qx-_mm256_loadu_pd(x+i), dy=qy-_mm256_loadu_pd(y+i), dz=qz-_mm256_loadu_pd(z+i);
            __m256d d=_mm256_setzero_pd(); d+=dx*dx; d+=dy*dy; d+=dz*dz;
            auto mask=static_cast<unsigned>(_mm256_movemask_pd(_mm256_cmp_pd(d,_mm256_set1_pd(worst),_CMP_LT_OQ)));
            // Visit only qualifying lanes, in ascending order. No horizontal distance reduction.
            while (mask) {
                const unsigned lane=std::countr_zero(mask);
                if (!result.addPoint(d[lane],order[i+lane])) return false;
                mask &= mask-1;
            }
        }
#endif
        for (;i<end;++i) {
            const double dx=q[0]-x[i], dy=q[1]-y[i], dz=q[2]-z[i];
            double d=0.; d+=dx*dx; d+=dy*dy; d+=dz*dz;
            if (d<worst && !result.addPoint(d,order[i])) return false;
        }
        return true;
    }
};
}
