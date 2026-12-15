// Cold, serial diagnostic only. Count successful ordinary new/new[] calls by
// innermost scope. Requested payload is cumulative, not peak or live memory.
#pragma once
#include <cstddef>
#include <cstdio>
#include <cstdlib>
#include <new>

namespace allocation_probe {
enum Stage { other, setup, vertices, inside_stack, edge_stack, flip, locator_reserve, constraints, erase_super, removed_set, surviving_map, fixed_remap, overlap_remap, split_remap, refinement, fixed_insert, overlap_insert, cavity, count };
inline constexpr const char *names[] = {"other", "cdt_setup", "cdt_vertices", "inside_stack", "edge_stack", "flips", "locator_reserve", "cdt_constraints", "cdt_erase_super", "removed_set", "surviving_map", "fixed_remap", "overlap_remap", "split_remap", "refinement", "fixed_insert", "overlap_insert", "constraint_cavity"};
static_assert(sizeof(names)/sizeof(*names) == count);
struct Total { unsigned long long requests, bytes; };
inline thread_local Total totals[count]{};
inline thread_local Stage stage=other;
inline thread_local bool active=false;
struct Scope {
    Stage prev;
    explicit Scope(Stage s):prev(stage){stage=s;}
    ~Scope(){stage=prev;}
};
struct Run {
    Run(){for(auto &t:totals) t={}; stage=other; active=true;}
    ~Run(){active=false; for(unsigned i=0;i<count;++i) std::fprintf(stderr,"ordinary_new\t%s\t%llu\t%llu\n",names[i],totals[i].requests,totals[i].bytes);}
};
}

#ifdef COACD_DEFINE_NEW_PROBE
void *operator new(std::size_t n) {
    for (;;) {
        if(auto p=std::malloc(n?n:1)) {
            using namespace allocation_probe;
            if(active){++totals[stage].requests; totals[stage].bytes+=n;}
            return p;
        }
        if(auto handler=std::get_new_handler()) handler(); else throw std::bad_alloc();
    }
}
void *operator new[](std::size_t n){return ::operator new(n);}
void operator delete(void *p) noexcept {std::free(p);}
void operator delete[](void *p) noexcept {std::free(p);}
void operator delete(void *p,std::size_t) noexcept {std::free(p);}
void operator delete[](void *p,std::size_t) noexcept {std::free(p);}
#endif
