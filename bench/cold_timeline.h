// Serial diagnostic overlay only. Never linked into normal solver builds.
#pragma once
#include <chrono>
#include <cstdio>
#include <stdexcept>
#include <vector>

namespace cold_trace {
using Clock = std::chrono::steady_clock;
struct Event { long long ns; char lane; const char *name; };
inline std::vector<Event> events;
inline Clock::time_point start;
inline const char *work = "other";
inline bool active = false;
inline bool truncated = false;

inline void mark(char lane, const char *name) {
    if (!active) return;
    if (events.size() == events.capacity()) { truncated = true; return; }
    events.push_back({std::chrono::duration_cast<std::chrono::nanoseconds>(Clock::now() - start).count(), lane, name});
}
struct Work {
    const char *previous;
    explicit Work(const char *name) : previous(work) { work = name; mark('W', name); }
    ~Work() { work = previous; mark('W', previous); }
};
struct Run {
    Run() {
        if (active) throw std::logic_error("nested cold trace");
        events.clear();
        events.reserve(1000000);
        truncated = false;
        active = true;
        start = Clock::now();
    }
    ~Run() {
        mark('E', "end");
        active = false;
        // Write only after the last timestamp. Renderer rejects incomplete traces.
        std::fputs("cold-trace\t1\n", stderr);
        for (auto e : events) std::fprintf(stderr, "%lld\t%c\t%s\n", e.ns, e.lane, e.name);
        std::fputs(truncated ? "overflow\n" : "complete\n", stderr);
    }
};
}
