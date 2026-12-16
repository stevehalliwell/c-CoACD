#include "deps.h"
#include "Triangulation.h"

#include <cstdio>
#include <deque>
#include <numeric>

extern "C" unsigned bulk_capacity_c99(unsigned);
extern "C" int bulk_schedule_c99(const deps_xy *, unsigned, const double *, unsigned *);
extern "C" int bulk_short_spans_c99();

namespace {
using Point = CDT::V2d<double>;

bool compare(unsigned count, unsigned mode)
{
    struct Task { unsigned first, last, parent; Point min, max; };
    std::vector<Point> points(3);
    std::vector<deps_xy> packed(3);
    Point low(0, 0), high(0, 0);
    for (unsigned i = 0; i < count; ++i) {
        const unsigned seed = (i * 1469598103u) ^ (i << 7);
        const double x = mode == 0 ? 0.0 : mode == 1 ? int(i % 7) - 3 : int(seed % 499) - 249;
        const double y = mode == 0 ? -0.0 : mode == 1 ? x : (int(seed % 227) - 113) * (mode == 2 ? 1024 : 0.125);
        points.emplace_back(x, y);
        packed.push_back({x, y});
        low = Point(std::min(low.x, x), std::min(low.y, y));
        high = Point(std::max(high.x, x), std::max(high.y, y));
    }
    const double bounds[] = {low.x, low.y, high.x, high.y};
    std::vector<unsigned> actual(2 * count + 2, ~0u);
    if (!bulk_schedule_c99(packed.data(), count, bounds, actual.data() + 1) ||
        actual.front() != ~0u || actual.back() != ~0u) return false;
    std::vector<unsigned> ids(count);
    std::iota(ids.begin(), ids.end(), 3u);
    std::deque<Task> queue{{0, count, 0, low, high}};
    const CDT::detail::less_than_x<double> cmpX(points);
    const CDT::detail::less_than_y<double> cmpY(points);
    const auto capacity = CDT::detail::maxQueueLengthBFSKDTree(count);
    unsigned out = 1;
    while (!queue.empty()) {
        if (queue.size() > capacity) return false;
        const auto task = queue.front();
        queue.pop_front();
        const unsigned middle = (task.first + task.last) / 2;
        Point right_min = task.min, left_max = task.max;
        if (task.last - task.first > 1) {
            auto first = ids.begin() + task.first, nth = ids.begin() + middle, last = ids.begin() + task.last;
            if (task.max.x - task.min.x >= task.max.y - task.min.y) {
                CDT::detail::portable_nth_element(first, nth, last, cmpX);
                right_min.x = left_max.x = points[*nth].x;
            } else {
                CDT::detail::portable_nth_element(first, nth, last, cmpY);
                right_min.y = left_max.y = points[*nth].y;
            }
        }
        const unsigned vertex = ids[middle];
        if (actual[out++] != vertex || actual[out++] != task.parent) return false;
        if (task.first < middle) queue.push_back({task.first, middle, vertex, task.min, left_max});
        if (middle + 1 < task.last) queue.push_back({middle + 1, task.last, vertex, right_min, task.max});
    }
    return out == 2 * count + 1;
}
}

int main()
{
    if (!bulk_short_spans_c99()) {
        std::fputs("Bulk scheduler short-span behavior changed\n", stderr);
        return 1;
    }
    for (unsigned i = 1; i <= 65536; ++i)
        if (bulk_capacity_c99(i) != CDT::detail::maxQueueLengthBFSKDTree(i)) {
            std::fprintf(stderr, "Bulk queue capacity changed at %u\n", i);
            return 1;
        }
    for (unsigned power = 2; power; power <<= 1)
        for (unsigned i : {power - 1, power, power + 1})
            if (bulk_capacity_c99(i) != CDT::detail::maxQueueLengthBFSKDTree(i)) return 1;
    if (bulk_capacity_c99(~0u) != CDT::detail::maxQueueLengthBFSKDTree(~0u)) return 1;
    size_t pairs = 0, traces = 0;
    for (unsigned mode = 0; mode < 4; ++mode) {
        for (unsigned count = 1; count <= 513; ++count) {
            if (!compare(count, mode)) {
                std::fprintf(stderr, "BFS order mismatch at %u points, mode %u\n", count, mode);
                return 1;
            }
            pairs += count;
            ++traces;
        }
        for (unsigned power = 1024; power <= 16384; power *= 2)
            for (unsigned count : {power - 1, power, power + 1}) {
                if (!compare(count, mode)) {
                    std::fprintf(stderr, "BFS order mismatch at %u points, mode %u\n", count, mode);
                    return 1;
                }
                pairs += count;
                ++traces;
            }
    }
    std::printf("CDT bulk order: %zu pairs match across %zu traces\n", pairs, traces);
}
