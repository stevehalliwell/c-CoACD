#pragma once

#include <cstdint>

namespace coacd::hull_experiment
{
    enum class Backend { baseline, box3d, qhull, convhull };

    struct Work {
        std::uint64_t calls = 0;
        std::uint64_t input_points = 0;
        std::uint64_t wall_ns = 0;
    };

    struct Slot {
        Backend backend = Backend::baseline;
        Work candidate, legacy;
        std::uint64_t declined = 0;
    };

    // Only compiled into the opt-in static build. The serial benchmark sets
    // this before solving; each trial/final slot falls back to its own baseline.
    struct Selection {
        Slot trial, final;
        Work trial_ordered_fallback;
        std::uint64_t clip_calls = 0, searches = 0, applied_splits = 0;
        bool count = false;
    };
    extern thread_local Selection selection;
}
