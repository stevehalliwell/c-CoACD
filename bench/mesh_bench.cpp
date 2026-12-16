#include "quality.h"
#ifdef COACD_EXPERIMENTAL_HULLS
#include "hull_experiment.h"
#endif

#ifdef COACD_COUNT_COLD_NEW
#define COACD_DEFINE_NEW_PROBE
#include "probes/allocation_scope.h"
#endif

#include <algorithm>
#include <bit>
#include <charconv>
#include <chrono>
#include <cmath>
#include <filesystem>
#include <fstream>
#include <iomanip>
#include <iostream>
#include <limits>
#include <locale>
#include <map>
#include <optional>
#include <sstream>
#include <stdexcept>
#include <string_view>
#include <utility>

#ifdef COACD_GCOV_COLD
extern "C" void __gcov_reset();
extern "C" void __gcov_dump();
#endif

extern "C" void bench_sha256(const uint8_t *bytes, size_t len, uint8_t *out);

namespace {
using bench::Point;
using bench::Parts;
using bench::Probe;
using coacd::Mesh;
using Clock = std::chrono::steady_clock;
using Bytes = std::vector<uint8_t>;
constexpr size_t mesh_limit = 350000;
constexpr size_t file_limit = 64 * 1024 * 1024;
constexpr std::string_view protocol = "coacd-bench-v1";

struct Settings { double threshold = .12; int hulls = 8, vertices = 32; };
struct Input { std::string name; Mesh mesh; std::vector<Probe> probes; };
struct Options {
    unsigned repeat = 3;
    std::string reference;
    std::map<std::string,double> max_fit_delta;
    std::vector<std::pair<std::string,std::string>> paths;
    std::map<std::string,std::vector<Probe>> probes;
    bool controls = true, help = false, qualify_only = false, cold_only = false;
#ifdef COACD_EXPERIMENTAL_HULLS
    coacd::hull_experiment::Selection hulls;
    std::filesystem::path hull_obj_dir;
#endif
};

void help() {
    std::cout << "Usage: zig build bench -- [--repeat 1..10] [--mesh ID FILE.obj]...\n"
                 "                       [--probe ID NAME clear|blocked X0 Y0 Z0 X1 Y1 Z1]...\n"
                 "                       [--no-controls] [--qualify-only | --cold-only]\n"
                 "                       [--reference REPORT.tsv] [--max-fit-delta ID FRACTION]...\n"
                 "Writes TSV to stdout. Fit distances use the source AABB diagonal as one unit.\n";
#ifdef COACD_EXPERIMENTAL_HULLS
    std::cout << "Experimental: --trial-hull BACKEND --final-hull BACKEND [--hull-smoke]\n"
                 "BACKEND: baseline, box3d, qhull, convhull. --hull-smoke requires --cold-only.\n"
                 "--hull-obj-dir NEW_DIR writes grouped, full-precision OBJ files after cold solves.\n";
#endif
}

[[noreturn]] void fail(const char *message) { throw std::runtime_error(message); }

bool valid_id(std::string_view s) {
    return !s.empty() && s.size() <= 48 && std::ranges::all_of(s,[](char c) {
        return (c >= 'a' && c <= 'z') || (c >= '0' && c <= '9') || c == '-';
    });
}

template<class T> T number(std::string_view s) {
    T value{};
    const auto [end, ec] = std::from_chars(s.data(), s.data() + s.size(), value);
    if (ec != std::errc{} || end != s.data() + s.size()) fail("invalid numeric argument");
    return value;
}

#ifdef COACD_EXPERIMENTAL_HULLS
coacd::hull_experiment::Backend hull_backend(std::string_view name) {
    using coacd::hull_experiment::Backend;
    if (name == "baseline") return Backend::baseline;
    if (name == "box3d") return Backend::box3d;
    if (name == "qhull") return Backend::qhull;
    if (name == "convhull") return Backend::convhull;
    fail("expected hull backend: baseline, box3d, qhull, or convhull");
}
#endif

Options parse_args(int argc, char **argv) {
    Options out;
    auto arg = [&](int &i) -> std::string_view {
        if (++i >= argc) fail("missing option value; see --help");
        return argv[i];
    };
    for (int i = 1; i < argc; ++i) {
        const std::string_view key = argv[i];
        if (key == "--help") out.help = true;
        else if (key == "--repeat") out.repeat = number<unsigned>(arg(i));
        else if (key == "--reference") out.reference = arg(i);
#ifdef COACD_EXPERIMENTAL_HULLS
        else if (key == "--trial-hull") out.hulls.trial.backend = hull_backend(arg(i));
        else if (key == "--final-hull") out.hulls.final.backend = hull_backend(arg(i));
        else if (key == "--hull-smoke") out.hulls.count = true;
        else if (key == "--hull-obj-dir") out.hull_obj_dir = arg(i);
#endif
        else if (key == "--max-fit-delta") {
            const auto id = arg(i);
            const double tolerance = number<double>(arg(i));
            if (!std::isfinite(tolerance) || tolerance < 0 || tolerance > 1 ||
                !out.max_fit_delta.emplace(id,tolerance).second) fail("expected one fit delta in [0,1] per mesh ID");
        } else if (key == "--no-controls") out.controls = false;
        else if (key == "--qualify-only") out.qualify_only = true;
        else if (key == "--cold-only") out.cold_only = true;
        else if (key == "--mesh") {
            const auto id = arg(i);
            const auto path = arg(i);
            if (!valid_id(id)) fail("mesh IDs must be 1..48 lowercase letters, digits, or hyphens");
            out.paths.emplace_back(id,path);
        } else if (key == "--probe") {
            const auto id = arg(i), name = arg(i), expected = arg(i);
            if (!valid_id(id) || !valid_id(name) || (expected != "clear" && expected != "blocked"))
                fail("expected a mesh ID, probe name, and clear or blocked");
            Probe p{std::string(name),{},{},expected == "blocked"};
            for (auto *point : {&p.start,&p.end}) for (double &x : *point) {
                x = number<double>(arg(i));
                if (!std::isfinite(x) || std::abs(x) > 1e6) fail("invalid probe coordinate");
            }
            if (p.start == p.end) fail("probe segment must have nonzero length");
            auto &probes = out.probes[std::string(id)];
            if (probes.size() == 8 || std::ranges::any_of(probes,[&](const Probe &old) { return old.name == name; }))
                fail("duplicate probe name or more than eight probes");
            probes.push_back(std::move(p));
        } else fail("unknown option; see --help");
    }
    if (out.repeat < 1 || out.repeat > 10) fail("repeat must be 1..10");
    if (out.paths.size() > 16 || (!out.controls && out.paths.empty())) fail("select 1..16 explicit meshes, or keep controls enabled");
    if (!out.max_fit_delta.empty() && out.reference.empty()) fail("max-fit-delta requires a reference");
    if (out.qualify_only && !out.reference.empty()) fail("qualify-only does not compare reference reports");
    if (out.qualify_only && out.cold_only) fail("qualify-only and cold-only are mutually exclusive");
#ifdef COACD_EXPERIMENTAL_HULLS
    if (out.hulls.count && !out.cold_only) fail("--hull-smoke requires --cold-only");
    if (!out.hull_obj_dir.empty() && !out.cold_only) fail("--hull-obj-dir requires --cold-only");
#endif
    std::map<std::string,bool> ids;
    if (out.controls) for (auto id : {"cube","l-prism","torus"}) ids.emplace(id,true);
    for (const auto &[id,path] : out.paths) if (!ids.emplace(id,true).second) fail("duplicate mesh ID");
    for (const auto &[id,probes] : out.probes) if (!ids.contains(id)) fail("probe references an unknown mesh ID");
    for (const auto &[id,tolerance] : out.max_fit_delta) if (!ids.contains(id)) fail("fit delta references an unknown mesh ID");
    return out;
}

Input prism(std::string name, std::vector<std::array<double,2>> loop, std::span<const std::array<int,3>> faces) {
    Mesh m;
    const int n = int(loop.size());
    for (double z : {0.,1.}) for (auto p : loop) m.vertices.push_back({p[0],p[1],z});
    for (auto f : faces) {
        m.indices.push_back({f[0],f[2],f[1]});
        m.indices.push_back({f[0]+n,f[1]+n,f[2]+n});
    }
    for (int a = 0; a < n; ++a) {
        const int b = (a+1)%n;
        m.indices.push_back({a,b,b+n});
        m.indices.push_back({a,b+n,a+n});
    }
    return {std::move(name),std::move(m),{}};
}

std::vector<Input> controls() {
    const std::array<int,3> square[] = {{0,1,2},{0,2,3}};
    auto cube = prism("cube", {{0,0},{1,0},{1,1},{0,1}},square);
    cube.probes = {{"center",{.5,.5,-1},{.5,.5,2},true},{"outside",{2,.5,-1},{2,.5,2},false}};
    const std::array<int,3> l_faces[] = {{0,1,2},{0,2,3},{0,3,4},{0,4,5}};
    auto l = prism("l-prism", {{0,0},{3,0},{3,1},{1,1},{1,3},{0,3}},l_faces);
    l.probes = {{"notch",{2,2,-1},{2,2,2},false},{"arm",{.5,2,-1},{.5,2,2},true}};
    Input torus{"torus",{},{{"hole",{0,0,-1},{0,0,1},false},{"ring",{1,0,-1},{1,0,1},true}}};
    constexpr int rings = 24, sides = 12;
    // Fixed-point circle keeps input bytes identical across CPU targets and libm versions.
    constexpr int64_t one = 1 << 20, tube = 314573;
    constexpr int64_t cosines[rings] = {
        one, 1012847, 908093, 741455, 524288, 271391, 0, -271391, -524288, -741455, -908093, -1012847,
        -one, -1012847, -908093, -741455, -524288, -271391, 0, 271391, 524288, 741455, 908093, 1012847,
    };
    const auto index = [](int i, int j) { return (i%rings)*sides+j%sides; };
    for (int i = 0; i < rings; ++i) for (int j = 0; j < sides; ++j) {
        const int64_t r = one*one + tube*cosines[2*j];
        torus.mesh.vertices.push_back({double(r*cosines[i])*0x1p-60,
                                      double(r*cosines[(i+18)%rings])*0x1p-60,
                                      double(tube*cosines[(2*j+18)%rings])*0x1p-40});
        torus.mesh.indices.push_back({index(i,j),index(i+1,j),index(i+1,j+1)});
        torus.mesh.indices.push_back({index(i,j),index(i+1,j+1),index(i,j+1)});
    }
    return {std::move(cube),std::move(l),std::move(torus)};
}

// Read the geometry-only benchmark format, not arbitrary OBJ surface syntax.
Mesh load_mesh(const std::string &path) {
    std::error_code error;
    const auto size = std::filesystem::file_size(path,error);
    if (error) fail("cannot stat mesh file");
    if (size > file_limit) fail("mesh file exceeds 64 MiB");
    std::ifstream in(path);
    if (!in) fail("cannot open mesh file");
    Mesh mesh;
    std::string line;
    while (std::getline(in,line)) {
        if (line.size() > 1024) fail("mesh line exceeds 1024 bytes");
        std::istringstream row(line);
        row.imbue(std::locale::classic());
        std::string tag, extra;
        if (!(row >> tag) || tag.starts_with('#')) continue;
        if (tag == "v") {
            Point p;
            if (!(row >> p[0] >> p[1] >> p[2]) || (row >> extra) ||
                !std::ranges::all_of(p,[](double x) { return std::isfinite(x) && std::abs(x) <= 1e6; }))
                fail("expected a finite XYZ vertex");
            if (mesh.vertices.size() == mesh_limit) fail("vertex limit exceeded");
            mesh.vertices.push_back(p);
        } else if (tag == "f") {
            std::array<int,3> t;
            if (!(row >> t[0] >> t[1] >> t[2]) || (row >> extra) ||
                !std::ranges::all_of(t,[&](int i) { return i > 0 && size_t(i) <= mesh.vertices.size(); }))
                fail("expected three positive vertex indices");
            if (mesh.indices.size() == mesh_limit) fail("triangle limit exceeded");
            for (auto &i : t) --i;
            const auto a = mesh.vertices[t[0]], b = mesh.vertices[t[1]], c = mesh.vertices[t[2]];
            const Point u{b[0]-a[0],b[1]-a[1],b[2]-a[2]}, v{c[0]-a[0],c[1]-a[1],c[2]-a[2]};
            if (u[0]*v[1] == u[1]*v[0] && u[0]*v[2] == u[2]*v[0] && u[1]*v[2] == u[2]*v[1])
                fail("degenerate triangle");
            mesh.indices.push_back(t);
        } else fail("benchmark mesh must contain only v, f, or comment lines");
    }
    if (in.bad() || mesh.vertices.size() < 4 || mesh.indices.size() < 4) fail("invalid or incomplete mesh");
    return mesh;
}

void append(Bytes &out, uint64_t word, unsigned width) {
    for (unsigned i = 0; i < width; ++i) out.push_back(uint8_t(word >> (8*i)));
}

Bytes ordered_bytes(std::span<const Mesh> meshes) {
    static_assert(std::numeric_limits<double>::is_iec559 && sizeof(double) == 8);
    Bytes out;
    append(out, meshes.size(), 8);
    for (const auto &mesh : meshes) {
        append(out, mesh.vertices.size(), 8);
        append(out, mesh.indices.size(), 8);
        for (auto p : mesh.vertices)
            for (double x : p) append(out, std::bit_cast<uint64_t>(x), 8);
        for (auto t : mesh.indices)
            for (int i : t) append(out, uint32_t(i), 4);
    }
    return out;
}

Bytes input_bytes(const Input &input) {
    auto bytes = ordered_bytes(std::span(&input.mesh,1));
    append(bytes,input.probes.size(),8);
    for (const auto &p : input.probes) {
        append(bytes,p.name.size(),8);
        bytes.insert(bytes.end(),p.name.begin(),p.name.end());
        append(bytes,p.blocked,1);
        for (auto point : {p.start,p.end}) for (double x : point) append(bytes,std::bit_cast<uint64_t>(x),8);
    }
    return bytes;
}

std::string sha(const Bytes &bytes) {
    const char digits[] = "0123456789abcdef";
    uint8_t digest[32];
    bench_sha256(bytes.data(),bytes.size(),digest);
    std::string out;
    for (auto x : digest) { out += digits[x >> 4]; out += digits[x & 15]; }
    return out;
}

Parts generate(const Mesh &mesh, Settings s, const coacd::PreparedMesh *prepared = nullptr,
               coacd::CutCache *cache = nullptr) {
    return coacd::CoACD(mesh,s.threshold,s.hulls,"off",20,1000,10,60,2,false,true,true,
                        s.vertices,false,.01,"ch",0,false,coacd::CutAuto,prepared,cache);
}

template<class F> auto timed(F f) {
    const auto start = Clock::now();
    auto result = f();
    const double ms = std::chrono::duration<double,std::milli>(Clock::now()-start).count();
    return std::pair{std::move(result),ms};
}

bool inside(const coacd::OutputRange &r, Settings s) {
    return s.threshold >= r.threshold_begin && s.threshold < r.threshold_end &&
           s.hulls >= r.hull_min && s.hulls <= r.hull_max && s.vertices >= r.vertex_min && s.vertices <= r.vertex_max;
}

std::optional<Settings> different_inside(const coacd::OutputRange &r, Settings s) {
    Settings other = s;
    if (r.threshold_begin > 0 && r.threshold_begin < s.threshold) other.threshold = r.threshold_begin;
    else if (std::nextafter(s.threshold,1.) < r.threshold_end && s.threshold < 1.) other.threshold = std::nextafter(s.threshold,1.);
    if (s.hulls < r.hull_max) ++other.hulls;
    else if (s.hulls > r.hull_min) --other.hulls;
    if (s.vertices < r.vertex_max) ++other.vertices;
    else if (s.vertices > r.vertex_min) --other.vertices;
    if (other.threshold == s.threshold && other.hulls == s.hulls && other.vertices == s.vertices) return {};
    if (!inside(r,other)) fail("constructed range check is outside the advertised range");
    return other;
}

struct Record {
    std::string mesh, output, probes;
    bench::Fit fit;
};

std::map<std::string,Record> read_reference(const std::string &path) {
    if (path.empty()) return {};
    std::error_code error;
    const auto size = std::filesystem::file_size(path,error);
    if (error) fail("cannot stat reference file");
    if (size > file_limit) fail("reference exceeds 64 MiB");
    std::ifstream in(path);
    std::string line;
    if (!std::getline(in,line) || line != std::string("meta\t") + std::string(protocol)) fail("incompatible benchmark reference");
    std::map<std::string,Record> records;
    while (std::getline(in,line)) {
        if (!line.starts_with("case\t")) continue;
        std::istringstream row(line);
        row.imbue(std::locale::classic());
        std::string tag, name, status, extra;
        Record r;
        auto &f = r.fit;
        if (!(row >> tag >> name >> r.mesh >> r.output >> f.hulls >> f.vertices >> f.exposed >>
              f.missed_rms >> f.missed_p95 >> f.excess_rms >> f.excess_p95 >> r.probes >> status) ||
            (row >> extra) || !valid_id(name) || r.mesh.size() != 64 || r.output.size() != 64 ||
            !std::isfinite(f.missed_rms) || !std::isfinite(f.missed_p95) ||
            !std::isfinite(f.excess_rms) || !std::isfinite(f.excess_p95)) fail("invalid reference case");
        if (status == "baseline" && !records.emplace(name,r).second) fail("duplicate reference case");
    }
    if (in.bad() || records.empty()) fail("reference contains no complete cases");
    return records;
}

std::string_view compare(const Record &r, const Record &ref, bool probes_pass, std::optional<double> tolerance) {
    if (r.mesh != ref.mesh) return "input_mismatch";
    if (!probes_pass || r.probes != ref.probes) return "probe_fail";
    if (r.output == ref.output) return "exact";
    if (!tolerance || r.probes == "none") return "ungraded";
    const auto &a = r.fit, &b = ref.fit;
    if (a.hulls > b.hulls || a.vertices > b.vertices) return "budget_fail";
    const double d = *tolerance;
    if (a.missed_rms > b.missed_rms+d || a.missed_p95 > b.missed_p95+d ||
        a.excess_rms > b.excess_rms+d || a.excess_p95 > b.excess_p95+d) return "fit_fail";
    return "equivalent";
}

void check_comparison() {
    constexpr double tolerance = .001;
    Record baseline{"input","reference","CB",{2,20,4096,.02,.03,.02,.03}};
    auto candidate = baseline;
    candidate.output = "different";
    if (compare(baseline,baseline,true,tolerance) != "exact" ||
        compare(candidate,baseline,true,tolerance) != "equivalent" ||
        compare(candidate,baseline,false,tolerance) != "probe_fail") fail("benchmark comparison controls failed");
    candidate.fit.vertices = 21;
    if (compare(candidate,baseline,true,tolerance) != "budget_fail") fail("benchmark comparison ignored vertex budget");
    candidate.fit.vertices = 20;
    candidate.fit.excess_p95 += .002;
    if (compare(candidate,baseline,true,tolerance) != "fit_fail") fail("benchmark comparison ignored fit delta");
    if (compare(candidate,baseline,true,{}) != "ungraded") fail("benchmark accepted changed hulls without a fit tolerance");
}

std::string safe_message(std::string message) {
    for (auto &c : message) if (c == '\n' || c == '\t' || c == '\r') c = ' ';
    return message;
}

#ifdef COACD_EXPERIMENTAL_HULLS
void export_hull_obj(const std::filesystem::path &directory, const std::string &id,
                     const Parts &hulls, std::string_view grade) {
    std::ofstream out(directory / (id + ".obj"), std::ios::binary);
    if (!out) fail("cannot create hull OBJ");
    out.imbue(std::locale::classic());
    out << std::setprecision(std::numeric_limits<double>::max_digits10);
    out << "# CoACD ordered hull export\n# Grade: " << grade << '\n';
    size_t offset = 1;
    for (size_t i = 0; i < hulls.size(); ++i) {
        const auto &h = hulls[i];
        out << "o hull_" << i << '\n';
        for (const auto &p : h.vertices) out << "v " << p[0] << ' ' << p[1] << ' ' << p[2] << '\n';
        for (const auto &t : h.indices) out << "f " << offset + t[0] << ' ' << offset + t[1] << ' ' << offset + t[2] << '\n';
        offset += h.vertices.size();
    }
    out.close();
    if (!out) fail("could not write complete hull OBJ");
}
#endif

bool run_case(const Input &input, const Options &o, const Record *ref) {
    const Settings target;
#ifdef COACD_EXPERIMENTAL_HULLS
    coacd::hull_experiment::selection = o.hulls;
#endif
    // Qualify before timing. Cold still includes the solver's in-call manifold check.
    coacd::PrepareMesh(input.mesh,"off",20);
    if (o.qualify_only) {
        std::cout << "qualified\t" << input.name << '\t' << input.mesh.vertices.size() << '\t'
                  << input.mesh.indices.size() << '\t' << sha(ordered_bytes(std::span(&input.mesh,1))) << '\n';
        return true;
    }
    Settings fill = target;
    fill.threshold = .08;
    Bytes cold_bytes;
    Parts reference_hulls;
    bool range_tested = false;
    std::map<std::string_view,std::vector<double>> samples;
    for (unsigned repeat = 0; repeat < o.repeat; ++repeat) {
        auto sample = [&](std::string_view mode, double ms, const coacd::CutCache *c = nullptr) {
            samples[mode].push_back(ms);
            std::cout << "sample\t" << input.name << '\t' << repeat+1 << '\t' << mode << '\t' << ms;
            if (c) std::cout << '\t' << c->partition_ms << '\t' << c->finalize_ms << '\t' << c->searched << '\t' << c->reused;
            else std::cout << "\t-\t-\t-\t-";
            std::cout << '\n';
        };
#ifdef COACD_GCOV_COLD
        __gcov_reset();  // Discard fixture qualification and calls outside the solve.
#endif
        auto [cold,cold_ms] = timed([&] {
#ifdef COACD_COUNT_COLD_NEW
            allocation_probe::Run allocation_counts;
#endif
            return generate(input.mesh,target);
        });
#ifdef COACD_GCOV_COLD
        __gcov_dump();   // Accumulate this solve before the next reset.
#endif
        sample("cold",cold_ms);
        if (repeat == 0) { cold_bytes = ordered_bytes(cold); reference_hulls = std::move(cold); }
        else if (ordered_bytes(cold) != cold_bytes) fail("ordered cold hulls differed between repeats");
        if (o.cold_only) continue;

        auto [prep,prep_ms] = timed([&] { return coacd::PrepareMesh(input.mesh,"off",20); });
        sample("prepare",prep_ms);
        auto [prepared,prepared_ms] = timed([&] { return generate({},target,&prep); });
        sample("prepared",prepared_ms);
        if (ordered_bytes(prepared) != cold_bytes) fail("prepared result differed from cold output");

        coacd::CutCache fresh;
        auto [recorded,recorded_ms] = timed([&] { return generate({},target,&prep,&fresh); });
        sample("cut-fresh",recorded_ms,&fresh);
        if (ordered_bytes(recorded) != cold_bytes) fail("recording scored cuts changed ordered hulls");

        coacd::CutCache cache;
        auto [filled,fill_ms] = timed([&] { return generate({},fill,&prep,&cache); });
        sample("cut-fill",fill_ms,&cache);
        auto [warm,warm_ms] = timed([&] { return generate({},target,&prep,&cache); });
        sample("cut-warm",warm_ms,&cache);
        if (ordered_bytes(warm) != cold_bytes) fail("scored-cut result differed from cold output");
        if (!inside(cache.output,target)) fail("advertised range excludes the requested setting");
        if (!range_tested) if (auto other = different_inside(cache.output,target)) {
            if (ordered_bytes(generate(input.mesh,*other)) != cold_bytes) fail("advertised range changed ordered hulls");
            range_tested = true;
            std::cout << "range\t" << input.name << '\t' << other->threshold << '\t' << other->hulls << '\t' << other->vertices << "\texact\n";
        }
    }
    if (!o.cold_only && !range_tested) std::cout << "range\t" << input.name << "\t-\t-\t-\tuntested\n";
    for (auto &[mode, times] : samples) {
        std::ranges::sort(times);
        const double median = (times[times.size()/2]+times[(times.size()-1)/2])*.5;
        std::cout << "median\t" << input.name << '\t' << mode << '\t' << median << '\n';
    }
#ifdef COACD_EXPERIMENTAL_HULLS
    if (o.hulls.count || !o.hull_obj_dir.empty()) {
        const bool closed = bench::closed_outward_hulls(reference_hulls);
        if (o.hulls.count) {
            const auto &selection = coacd::hull_experiment::selection;
            std::cout << "hull-smoke\t" << input.name << '\t'
                      << selection.trial.candidate.calls << '\t' << selection.trial.declined << '\t'
                      << selection.final.candidate.calls << '\t' << selection.final.declined << '\t'
                      << (closed ? "pass" : "fail") << '\n';
            std::cout << "hull-search\t" << input.name << '\t' << selection.clip_calls << '\t'
                      << selection.searches << '\t' << selection.applied_splits << '\n';
            const auto emit = [&](std::string_view path, const coacd::hull_experiment::Work &work) {
                std::cout << "hull-work\t" << input.name << '\t' << path << '\t'
                          << work.calls << '\t' << work.input_points << '\t' << work.wall_ns << '\n';
            };
            emit("trial-candidate", selection.trial.candidate);
            emit("trial-quickhull", selection.trial.legacy);
            emit("trial-local-fallback", selection.trial_ordered_fallback);
            emit("final-candidate", selection.final.candidate);
            emit("final-local", selection.final.legacy);
        }
        if (!closed) fail("output hulls are not closed, nondegenerate, and outward wound");
    }
#endif
    const auto fit = bench::measure_fit(input.mesh,reference_hulls);
    const auto blocked = bench::probe_results(reference_hulls,input.probes);
    bool probes_pass = true;
    std::string signature;
    for (size_t i = 0; i < blocked.size(); ++i) {
        const auto &probe = input.probes[i];
        const bool pass = blocked[i] == probe.blocked;
        probes_pass &= pass;
        signature += blocked[i] ? 'B' : 'C';
        std::cout << "probe\t" << input.name << '\t' << probe.name << '\t' << (blocked[i] ? "blocked" : "clear")
                  << '\t' << (pass ? "pass" : "fail") << '\n';
    }
    Record r{sha(input_bytes(input)),sha(cold_bytes),signature.empty() ? "none" : signature,fit};
    const auto delta = o.max_fit_delta.find(input.name);
    const std::optional<double> tolerance = delta == o.max_fit_delta.end() ? std::nullopt : std::optional(delta->second);
    const bool within_caps = fit.hulls <= size_t(target.hulls) && std::ranges::all_of(reference_hulls,[&](const auto &h) {
        return h.vertices.size() <= size_t(target.vertices);
    });
    const auto status = !within_caps ? "budget_fail" : ref ? compare(r,*ref,probes_pass,tolerance) :
        !probes_pass ? "probe_fail" : o.reference.empty() ? "baseline" : "missing_reference";
    std::cout << "case\t" << input.name << '\t' << r.mesh << '\t' << r.output << '\t' << fit.hulls << '\t'
              << fit.vertices << '\t' << fit.exposed << '\t' << fit.missed_rms << '\t' << fit.missed_p95 << '\t'
              << fit.excess_rms << '\t' << fit.excess_p95 << '\t' << r.probes << '\t' << status << '\n';
#ifdef COACD_EXPERIMENTAL_HULLS
    // A valid mesh that fails the fit gate is useful for visual diagnosis.
    if (!o.hull_obj_dir.empty()) export_hull_obj(o.hull_obj_dir, input.name, reference_hulls, status);
#endif
    return status == "baseline" || status == "exact" || status == "equivalent";
}
}

int main(int argc, char **argv) {
    std::cout.imbue(std::locale::classic());
    std::cout << std::setprecision(17);
    try {
        const auto options = parse_args(argc,argv);
        if (options.help) { help(); return 0; }
        coacd::set_log_level("off");
        std::cout << "meta\t" << protocol << '\n';
        std::cout << "build\t" << BENCH_ZIG << '\t' << BENCH_OPTIMIZE << '\t' << BENCH_CPU << '\n';
        if (options.cold_only) std::cout << "scope\tcold-only\n";
        bench::check_quality_controls();
        check_comparison();
        std::cout << "self-test\tquality-controls\tpass\n";
        const auto refs = read_reference(options.reference);
#ifdef COACD_EXPERIMENTAL_HULLS
        if (!options.hull_obj_dir.empty() && !std::filesystem::create_directory(options.hull_obj_dir))
            fail("--hull-obj-dir must name a new directory");
#endif
        bool passed = true;
        const auto run = [&](Input m) {
            try {
                if (auto p = options.probes.find(m.name); p != options.probes.end()) {
                    for (const auto &probe : p->second) {
                        if (std::ranges::any_of(m.probes,[&](const Probe &old) { return old.name == probe.name; }))
                            fail("probe name collides with a built-in probe");
                        m.probes.push_back(probe);
                    }
                }
                const auto r = refs.find(m.name);
                return run_case(m,options,r == refs.end() ? nullptr : &r->second);
            } catch (const std::exception &e) {
                std::cout << "error\t" << m.name << '\t' << safe_message(e.what()) << '\n';
                return false;
            }
        };
        if (options.controls) for (auto &input : controls()) passed &= run(std::move(input));
        for (const auto &[name,path] : options.paths) {
            try {
                passed &= run({name,load_mesh(path),{}});
            } catch (const std::exception &e) {
                std::cout << "error\t" << name << '\t' << safe_message(e.what()) << '\n';
                passed = false;
            }
        }
        return passed ? 0 : 1;
    } catch (const std::exception &e) {
        std::cout << "error\t-\t" << safe_message(e.what()) << '\n';
        return 1;
    }
}
