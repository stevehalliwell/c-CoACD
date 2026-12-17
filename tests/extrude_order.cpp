#include "process.h"
#include "hull_workspace.h"

#include <bit>
#include <cstdint>
#include <cstdio>
#include <span>
#include <string_view>

namespace {
using namespace coacd;

Model box(double x, size_t rows, HullScratch &scratch)
{
    Model model;
    const vec3d diagonal[] = {{x, 0, 0}, {x + 1, 1, 1}};
    ComputeApxPoints(diagonal, model, "box", scratch);
    model.bbox[0] = x + 3;
    model.barycenter[0] = x + 4;
    model.m_rot[0][0] = x + 5;
    for (size_t i = 8; i < rows; ++i)
    {
        const vec3d point = model.points[i % 8];
        model.points.push_back(point);
    }
    return model;
}

Model oblique_tetra(bool positive)
{
    Model model;
    model.points = {{0, 0, 0}, {1, 0, 0.75}, {0, 1, 0.5},
                    positive ? vec3d{0.2, 0.3, 0.9} : vec3d{-0.2, -0.3, -0.9}};
    model.triangles = {{0, 1, 2}, {0, 3, 1}, {0, 2, 3}, {1, 3, 2}};
    if (positive)
        for (auto &face : model.triangles) std::swap(face[1], face[2]);
    return model;
}

bool same(const Model &a, const Model &b)
{
    return a.points == b.points && a.triangles == b.triangles &&
           std::equal(a.bbox, a.bbox + 6, b.bbox) &&
           std::equal(a.barycenter, a.barycenter + 3, b.barycenter) && a.m_rot == b.m_rot;
}

void dump(std::string_view name, std::span<const Model> meshes, bool enabled)
{
    if (!enabled) return;
    std::printf("%.*s %zu\n", static_cast<int>(name.size()), name.data(), meshes.size());
    const auto word = [](double x) {
        std::printf(" %016llx", static_cast<unsigned long long>(std::bit_cast<uint64_t>(x)));
    };
    for (const auto &mesh : meshes)
    {
        std::printf("mesh %zu %zu", mesh.points.size(), mesh.triangles.size());
        for (double x : mesh.bbox) word(x);
        for (double x : mesh.barycenter) word(x);
        for (const auto &row : mesh.m_rot)
            for (double x : row) word(x);
        std::putchar('\n');
        for (const auto &point : mesh.points)
        {
            for (double x : point) word(x);
            std::putchar('\n');
        }
        for (const auto &face : mesh.triangles) std::printf(" %d %d %d\n", face[0], face[1], face[2]);
    }
}

bool check_indecisive_faces()
{
    Params params;
    params.apx_mode = "box";
    HullScratch scratch;
    Model flat;
    flat.points = {{0, 0, 0}, {1, 0, 0}, {0, 1, 0}};
    flat.triangles = {{0, 1, 2}};
    vector<Model> all_indecisive{flat};
    ExtrudeConvexHulls(all_indecisive, params, scratch);
    if (!same(all_indecisive[0], flat)) return false;

    vector<Model> thin{box(0, 8, scratch), box(1, 8, scratch)};
    for (auto &mesh : thin)
        for (auto &point : mesh.points) point[2] *= 1e-9;
    auto later_face = thin;
    auto decisive_first = thin;
    // The first two faces are on top. No point is more than 1e-8 from them.
    for (auto &mesh : decisive_first)
        mesh.triangles.erase(mesh.triangles.begin(), mesh.triangles.begin() + 2);
    ExtrudeConvexHulls(decisive_first, params, scratch);
    ExtrudeConvexHulls(later_face, params, scratch);
    return later_face[0].points != thin[0].points && later_face[1].points != thin[1].points &&
           same(later_face[0], decisive_first[0]) && same(later_face[1], decisive_first[1]);
}

bool check_mode(const char *mode, bool ordered)
{
    Params params;
    params.apx_mode = mode;
    params.extrude_margin = 0.0123;
    HullScratch scratch;

    // Exact fit, one row over, then small again: each pair is active and the groups are far apart.
    const vector<Model> originals{box(0, 64, scratch), box(1, 64, scratch),
                                  box(10, 65, scratch), box(11, 64, scratch),
                                  box(20, 8, scratch), box(21, 8, scratch), box(22, 8, scratch),
                                  box(40, 8, scratch)};
    auto mixed = originals;
    ExtrudeConvexHulls(mixed, params, scratch);
    dump(mode, mixed, ordered);
    for (size_t i = 0; i + 1 < mixed.size(); ++i)
        if (mixed[i].points == originals[i].points || mixed[i].bbox[0] != 0) return false;
    if (!same(mixed.back(), originals.back())) return false;

    // Distance is exactly epsilon. Both models, including self-pairs, must be untouched.
    const vector<Model> boundary{box(0, 8, scratch), box(1.125, 8, scratch)};
    auto declined = boundary;
    ExtrudeConvexHulls(declined, params, scratch, 0.125);
    dump("eps boundary", declined, ordered);
    if (!same(declined[0], boundary[0]) || !same(declined[1], boundary[1])) return false;

    const vector<Model> tetra{oblique_tetra(true), oblique_tetra(false)};
    auto oblique = tetra;
    ExtrudeConvexHulls(oblique, params, scratch);
    dump("oblique pair", oblique, ordered);
    if (oblique[0].points == tetra[0].points || oblique[1].points == tetra[1].points) return false;

    auto single = tetra[0];
    ExtrudeCH(single, Plane{0.75, 0.5, -1.0, 0}, params, scratch, params.extrude_margin);
    dump("single hull", std::span<const Model>(&single, 1), ordered);
    return single.points != tetra[0].points;
}
}

int main(int argc, char **argv)
{
    coacd::set_log_level("off");
    const bool ordered = argc == 2 && std::string_view(argv[1]) == "--ordered";
    for (const char *mode : {"ch", "box"})
    {
        if (check_mode(mode, ordered)) continue;
        std::fprintf(stderr, "Extrusion check failed: %s\n", mode);
        return 1;
    }
    if (!check_indecisive_faces())
    {
        std::fprintf(stderr, "Extrusion indecisive face check failed\n");
        return 1;
    }
    return 0;
}
