// Serial diagnostic only. Pair with the ordinary-new hook, without other stage attribution.
#pragma once
#include "allocation_scope.h"
namespace container_calls {
enum Site { inside_ctor, inside_push, edge_ctor, edge_push, merge_empty, merge_points, merge_faces, recover, count };
inline constexpr const char* names[]{"inside_ctor","inside_push","edge_ctor","edge_push","merge_empty","merge_points","merge_faces","recover"};
struct Stats { unsigned long long calls, hits, requests, bytes; };
inline Stats stats[count]{};
inline unsigned long long arenaCalls[2]{}, arenaBytes[2]{};
struct Interval {
    Site site;
    allocation_probe::Total start;
    explicit Interval(Site s):site(s),start(allocation_probe::totals[allocation_probe::other]) {}
    void finish() {
        const auto end=allocation_probe::totals[allocation_probe::other];
        auto &s=stats[site]; ++s.calls; s.hits+=end.requests!=start.requests;
        s.requests+=end.requests-start.requests; s.bytes+=end.bytes-start.bytes;
    }
    void next(Site s) { finish(); site=s; start=allocation_probe::totals[allocation_probe::other]; }
};
inline void arena(bool upstream, std::size_t bytes) { ++arenaCalls[upstream]; arenaBytes[upstream]+=bytes; }
struct Run {
    Run() { for(auto& s:stats) s={}; for(auto& n:arenaCalls) n=0; for(auto& n:arenaBytes) n=0; }
    ~Run() {
        for(unsigned i=0;i<count;++i) { const auto s=stats[i]; std::fprintf(stderr,"container\t%s\t%llu\t%llu\t%llu\t%llu\n",names[i],s.calls,s.hits,s.requests,s.bytes); }
        for(unsigned i=0;i<2;++i) std::fprintf(stderr,"clip_resource\t%s\t%llu\t%llu\n",i?"upstream":"buffer",arenaCalls[i],arenaBytes[i]);
    }
};
}
