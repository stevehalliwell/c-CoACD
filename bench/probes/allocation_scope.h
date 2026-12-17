// Cold, serial diagnostic only. Count successful ordinary new/new[] calls by
// innermost scope. Requested payload is cumulative, not peak or live memory.
#pragma once
#include <cstddef>
#include <cstdio>
#include <cstdlib>
#include <limits>
#include <new>

namespace allocation_probe {
enum Stage { other, setup, vertices, inside_stack, edge_stack, flip, locator_reserve, constraints, erase_super, removed_set, surviving_map, fixed_remap, overlap_remap, split_remap, refinement, fixed_insert, overlap_insert, cavity, count };
inline constexpr const char *names[] = {"other", "cdt_setup", "cdt_vertices", "inside_stack", "edge_stack", "flips", "locator_reserve", "cdt_constraints", "cdt_erase_super", "removed_set", "surviving_map", "fixed_remap", "overlap_remap", "split_remap", "refinement", "fixed_insert", "overlap_insert", "constraint_cavity"};
static_assert(sizeof(names)/sizeof(*names) == count);
struct Total { unsigned long long requests, bytes; };
inline thread_local Total totals[count]{};
inline thread_local Stage stage=other;
inline thread_local bool active=false;

#ifdef COACD_PROFILE_PHASE_PAYLOAD
#if defined(_OPENMP) || defined(WITH_STD_THREADS)
#error "Phase payload requires a serial solver"
#endif
struct alignas(std::max_align_t) PayloadHeader { std::size_t tracked_bytes; };
inline thread_local std::size_t live_payload=0;
inline thread_local std::size_t peak_payload=0;

inline void phase_payload(const char *boundary) noexcept {
    if (!active) return;
    std::fprintf(stderr,"phase_payload\t%s\t%zu\t%zu\n",boundary,live_payload,peak_payload);
    peak_payload=live_payload;
}
#endif

struct Scope {
    Stage prev;
    explicit Scope(Stage s):prev(stage){stage=s;}
    ~Scope(){stage=prev;}
};
struct Run {
    Run(){
        for(auto &t:totals) t={};
        stage=other;
        active=true;
#ifdef COACD_PROFILE_PHASE_PAYLOAD
        peak_payload=live_payload;
#endif
    }
    ~Run(){
#ifdef COACD_PROFILE_PHASE_PAYLOAD
        phase_payload("solve_return");
#endif
        active=false;
        for(unsigned i=0;i<count;++i) std::fprintf(stderr,"ordinary_new\t%s\t%llu\t%llu\n",names[i],totals[i].requests,totals[i].bytes);
    }
};
}

#ifdef COACD_DEFINE_NEW_PROBE
void *operator new(std::size_t n) {
    using namespace allocation_probe;
    auto bytes = n ? n : 1;
#ifdef COACD_PROFILE_PHASE_PAYLOAD
    if (bytes > (std::numeric_limits<std::size_t>::max)() - sizeof(PayloadHeader)) throw std::bad_alloc();
    bytes += sizeof(PayloadHeader);
#endif
    for (;;) {
        if(auto p=std::malloc(bytes)) {
            if(active){++totals[stage].requests; totals[stage].bytes+=n;}
#ifdef COACD_PROFILE_PHASE_PAYLOAD
            auto *header = ::new (p) PayloadHeader{active ? n : 0};
            live_payload += header->tracked_bytes;
            if (peak_payload < live_payload) peak_payload = live_payload;
            return header + 1;
#else
            return p;
#endif
        }
        if(auto handler=std::get_new_handler()) handler(); else throw std::bad_alloc();
    }
}
void *operator new[](std::size_t n){return ::operator new(n);}
void operator delete(void *p) noexcept {
#ifdef COACD_PROFILE_PHASE_PAYLOAD
    if (!p) return;
    auto *header = static_cast<allocation_probe::PayloadHeader *>(p) - 1;
    allocation_probe::live_payload -= header->tracked_bytes;
    p = header;
#endif
    std::free(p);
}
void operator delete[](void *p) noexcept {::operator delete(p);}
void operator delete(void *p,std::size_t) noexcept {::operator delete(p);}
void operator delete[](void *p,std::size_t) noexcept {::operator delete(p);}
#endif
