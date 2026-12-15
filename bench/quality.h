#pragma once
#include "coacd.h"
#include <span>
#include <string>

namespace bench {
using Point = std::array<double, 3>;
using Parts = std::vector<coacd::Mesh>;

struct Probe {
    std::string name;
    Point start, end;
    bool blocked;
};

struct Fit {
    size_t hulls = 0, vertices = 0, exposed = 0;
    double missed_rms = 0, missed_p95 = 0, excess_rms = 0, excess_p95 = 0;
};

constexpr size_t sample_count = 4096;
#ifdef COACD_EXPERIMENTAL_HULLS
bool closed_outward_hulls(const Parts &parts);
#endif
Fit measure_fit(const coacd::Mesh &mesh, const Parts &parts);
std::vector<bool> probe_results(const Parts &parts, std::span<const Probe> probes);
void check_quality_controls();
}
