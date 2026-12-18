#include "../public/coacd.h"
#include "../public/coacd_c.h"

#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <exception>

#ifndef COACD_EXPECT_REPAIR
#define COACD_EXPECT_REPAIR 0
#endif

#define CHECK(expr) do { if (!(expr)) { \
    std::fprintf(stderr, "check_preprocess:%d: %s\n", __LINE__, #expr); std::exit(1); \
} } while (0)

namespace {
coacd::Mesh box() {
    return {{{0,0,0}, {1,0,0}, {1,1,0}, {0,1,0}, {0,0,1}, {1,0,1}, {1,1,1}, {0,1,1}},
            {{0,2,1}, {0,3,2}, {4,5,6}, {4,6,7}, {0,1,5}, {0,5,4},
             {1,2,6}, {1,6,5}, {2,3,7}, {2,7,6}, {3,0,4}, {3,4,7}}};
}

void expect_refusal(const coacd::Mesh &mesh, const char *mode, const char *message) {
    try {
        (void)coacd::PrepareMesh(mesh, mode, 16);
    } catch (const std::exception &error) {
        CHECK(std::strstr(error.what(), message));
        return;
    }
    CHECK(false);
}

void check_repair(const coacd::Mesh &mesh, const char *mode) {
    const auto source = mesh;
    const auto prepared = coacd::PrepareMesh(mesh, mode, 16);
    CHECK(prepared.mesh.indices.size() > mesh.indices.size());
    CHECK(mesh.vertices == source.vertices && mesh.indices == source.indices);
    for (const auto &p : prepared.mesh.vertices)
        for (int a = 0; a < 3; ++a)
            CHECK(p[a] >= prepared.search_bounds[2*a] && p[a] <= prepared.search_bounds[2*a+1]);
}

void check_c_context(const coacd::Mesh &mesh) {
    std::vector<float> xyz;
    std::vector<uint32_t> indices;
    for (const auto &p : mesh.vertices)
        for (double v : p) xyz.push_back(float(v));
    for (const auto &t : mesh.indices)
        for (int i : t) indices.push_back(uint32_t(i));

    auto config = coacd_c_config_defaults();
    config.prep_resolution = 16;
    coacd_c_context *context = nullptr;
    config.preprocess = COACD_C_PREPROCESS_OFF;
    auto issue = coacd_c_context_create(&config, xyz.data(), xyz.size()/3, indices.data(), indices.size(), &context);
    CHECK(issue && std::strstr(issue, "2-manifold") && !context);
    config.preprocess = COACD_C_PREPROCESS_AUTO;
    issue = coacd_c_context_create(&config, xyz.data(), xyz.size()/3, indices.data(), indices.size(), &context);
    if (!COACD_EXPECT_REPAIR) {
        CHECK(issue && std::strstr(issue, "2-manifold") && !context);
        config.preprocess = COACD_C_PREPROCESS_ON;
        issue = coacd_c_context_create(&config, xyz.data(), xyz.size()/3, indices.data(), indices.size(), &context);
        CHECK(issue && std::strstr(issue, "does not support") && !context);
        return;
    }
    if (issue) std::fprintf(stderr, "%s\n", issue);
    CHECK(!issue && context);

    auto run = coacd_c_run_defaults();
    run.threshold = 0.60;
    coacd_c_hull hulls[8], warm_hulls[8];
    float points[8*32*3], warm_points[8*32*3];
    coacd_c_result fresh{hulls, 8, points, 8*32, 0, 0};
    coacd_c_result warm{warm_hulls, 8, warm_points, 8*32, 0, 0};
    issue = coacd_c_context_run(context, &run, &fresh, nullptr);
    if (issue) std::fprintf(stderr, "%s\n", issue);
    CHECK(!issue && fresh.hull_count > 0);
    // No raw mesh is needed on repeat calls; preparation is independently owned.
    CHECK(!coacd_c_context_run(context, &run, &warm, nullptr));
    CHECK(warm.hull_count == fresh.hull_count && warm.point_count == fresh.point_count);
    for (size_t i = 0; i < fresh.hull_count; ++i) {
        CHECK(hulls[i].first_point == warm_hulls[i].first_point);
        CHECK(hulls[i].point_count == warm_hulls[i].point_count);
    }
    CHECK(!std::memcmp(points, warm_points, 3 * fresh.point_count * sizeof(float)));
    coacd_c_context_destroy(context);
}
}

int main() {
    coacd::set_log_level("off");
    const auto closed = box();
    const auto automatic = coacd::PrepareMesh(closed, "auto", 16);
    const auto strict = coacd::PrepareMesh(closed, "off", 16);
    CHECK(automatic.mesh.vertices == strict.mesh.vertices && automatic.mesh.indices == strict.mesh.indices);
    CHECK(automatic.asset_bounds == strict.asset_bounds && automatic.search_bounds == strict.search_bounds);

    auto open = closed;
    open.indices.resize(open.indices.size() - 2);
    expect_refusal(open, "off", "2-manifold");

    auto intersect = closed;
    for (auto p : closed.vertices) {
        for (double &v : p) v += 0.4;
        intersect.vertices.push_back(p);
    }
    for (auto t : closed.indices) intersect.indices.push_back({t[0]+8, t[1]+8, t[2]+8});
    expect_refusal(intersect, "off", "self-intersects");

    if (COACD_EXPECT_REPAIR) {
        check_repair(open, "auto");
        check_repair(intersect, "auto");
        check_repair(closed, "on");
    } else {
        expect_refusal(open, "auto", "2-manifold");
        expect_refusal(closed, "on", "does not support");
        bool refused = false;
        try {
            (void)coacd::CoACD(closed, 0.6, 8, "on");
        } catch (const std::exception &error) {
            refused = std::strstr(error.what(), "does not support") != nullptr;
        }
        CHECK(refused);
    }
    check_c_context(open);
    return 0;
}
