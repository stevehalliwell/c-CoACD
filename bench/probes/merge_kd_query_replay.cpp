// Clean isolated timing for a candidate linked as kd_candidate_nearest.
// Tree construction, exact comparison, and input loading are untimed.
#include "merge_kd_query_capture.h"
#include "src/score_kd3.h"

#include <algorithm>
#include <chrono>
#include <cmath>
#include <cstring>
#include <memory>
#include <vector>

extern "C" size_t kd_candidate_nearest(const KdTree *, const double *, size_t, size_t *, double *, KdFrame *);

namespace {
using namespace coacd::kd_query_capture;
constexpr size_t neighbors = 10;
struct Group {
    std::vector<Point> target, queries;
    std::unique_ptr<unsigned char[]> backing;
    KdTree tree{};

    bool build()
    {
        size_t bytes;
        if (!kd_bytes(target.size(), &bytes)) return false;
        backing = std::make_unique_for_overwrite<unsigned char[]>(bytes);
        KdFrame frames[kd_inline_frames];
        return kd_build({target.data(), target.size(), sizeof(Point)}, backing.get(), bytes,
                        frames, kd_inline_frames, &tree) == DEPS_OK;
    }
};

bool load(std::FILE *file, std::vector<Group> &groups)
{
    char header[sizeof(magic) - 1];
    if (std::fread(header, 1, sizeof(header), file) != sizeof(header) ||
        std::memcmp(header, magic, sizeof(header))) return false;
    size_t remaining = max_bytes - sizeof(header);
    for (;;) {
        uint64_t counts[2];
        const auto got = std::fread(counts, 1, sizeof(counts), file);
        if (!got && std::feof(file) && !std::ferror(file)) return !groups.empty();
        if (got != sizeof(counts) || groups.size() == max_groups || !counts[0] || !counts[1] ||
            counts[0] > max_rows || counts[1] > max_rows) return false;
        const size_t bytes = sizeof(counts) + (counts[0] + counts[1]) * sizeof(Point);
        if (bytes > remaining) return false;
        remaining -= bytes;
        auto &group = groups.emplace_back();
        group.target.resize(counts[0]);
        group.queries.resize(counts[1]);
        if (std::fread(group.target.data(), sizeof(Point), counts[0], file) != counts[0] ||
            std::fread(group.queries.data(), sizeof(Point), counts[1], file) != counts[1]) return false;
        const auto finite = [](const Point &p) {
            return std::isfinite(p[0]) && std::isfinite(p[1]) && std::isfinite(p[2]);
        };
        if (!std::ranges::all_of(group.target, finite) || !std::ranges::all_of(group.queries, finite) ||
            !group.build()) return false;
    }
}

bool exact(const Group &group)
{
    KdFrame frames[kd_inline_frames];
    for (const auto &q : group.queries) {
        size_t ids[neighbors]{}, candidate_ids[neighbors]{};
        double squared[neighbors]{}, candidate_squared[neighbors]{};
        const auto count = kd_nearest(&group.tree, q.data(), neighbors, ids, squared, frames);
        const auto candidate_count = kd_candidate_nearest(&group.tree, q.data(), neighbors, candidate_ids, candidate_squared, frames);
        if (count > neighbors || count != candidate_count ||
            std::memcmp(ids, candidate_ids, count * sizeof(ids[0])) ||
            std::memcmp(squared, candidate_squared, sizeof(squared))) return false;
    }
    return true;
}

bool directed()
{
    for (const size_t points : {0, 1, 8, 9, 10, 11, 20, 31, 128}) {
        Group group;
        constexpr Point shell[]{{1, 0, 0}, {-1, 0, 0}, {0, 1, 0}, {0, -1, 0}, {0, 0, 1}, {0, 0, -1}};
        for (size_t i = 0; i < points; ++i) group.target.push_back(shell[i % std::size(shell)]);
        group.queries = {{0, -0.0, 0}, {1, 0, 0}, {std::nextafter(1.0, 2.0), 0, 0}, {1e155, 0, 0}};
        if (!group.build() || !exact(group)) return false;
    }
    return true;
}

template<auto nearest> double measure(const std::vector<Group> &groups, size_t loops, size_t queries, size_t &returned)
{
    KdFrame frames[kd_inline_frames];
    size_t ids[neighbors], count = 0;
    double squared[neighbors];
    const auto start = std::chrono::steady_clock::now();
    for (size_t i = 0; i < loops; ++i)
        for (const auto &group : groups)
            for (const auto &q : group.queries)
                count += nearest(&group.tree, q.data(), neighbors, ids, squared, frames);
    const auto elapsed = std::chrono::steady_clock::now() - start;
    returned = count;
    return std::chrono::duration<double, std::nano>(elapsed).count() / (loops * queries);
}

bool replay(const std::vector<Group> &groups, int input)
{
    size_t queries = 0;
    for (const auto &group : groups) {
        if (!exact(group)) return false;
        queries += group.queries.size();
    }
    const size_t loops = 1 + (119999 / queries);
    size_t expected;
    measure<kd_nearest>(groups, 1, queries, expected);
    size_t candidate_warmup;
    measure<kd_candidate_nearest>(groups, 1, queries, candidate_warmup);
    if (candidate_warmup != expected) return false;
    for (int block = 0; block < 6; ++block) {
        for (int slot = 0; slot < 4; ++slot) {
            const bool candidate = (slot == 1 || slot == 2) != bool(block % 2);
            size_t returned;
            const double ns = candidate ? measure<kd_candidate_nearest>(groups, loops, queries, returned)
                                        : measure<kd_nearest>(groups, loops, queries, returned);
            if (returned != expected * loops) return false;
            std::printf("%d\t%zu\t%zu\t%zu\t%d\t%d\t%s\t%.3f\n", input, groups.size(), queries, loops,
                        block + 1, slot + 1, candidate ? "candidate" : "baseline", ns);
        }
    }
    return std::ranges::all_of(groups, exact);
}
}

int main(int argc, char **argv)
{
    constexpr const char *usage = "Usage: merge-kd-query-replay CAPTURE.bin [CAPTURE.bin ...]\n"
                                  "Compare exact top-ten queries and emit query-only TSV. Require exit 0.\n";
    if (argc == 2 && std::strcmp(argv[1], "--help") == 0) { std::fputs(usage, stdout); return 0; }
    if (argc < 2 || argv[1][0] == '-') { std::fputs(usage, stderr); return 2; }
    try {
        if (!directed()) { std::fputs("merge KD replay: directed neighbor mismatch\n", stderr); return 1; }
        std::puts("input\tgroups\tqueries\tloops\tblock\tslot\tbackend\tns_per_query");
        for (int i = 1; i < argc; ++i) {
            std::vector<Group> groups;
            std::unique_ptr<std::FILE, decltype(&std::fclose)> file(std::fopen(argv[i], "rb"), std::fclose);
            if (!file || !load(file.get(), groups)) {
                std::fprintf(stderr, "merge KD replay: invalid or missing capture: %s\n", argv[i]);
                return 1;
            }
            file.reset();
            if (!replay(groups, i)) {
                std::fprintf(stderr, "merge KD replay: ordered neighbor mismatch: %s\n", argv[i]);
                return 1;
            }
        }
    } catch (const std::bad_alloc &) {
        std::fputs("merge KD replay: allocation failed\n", stderr);
        return 1;
    }
    return std::fflush(stdout) != 0;
}
