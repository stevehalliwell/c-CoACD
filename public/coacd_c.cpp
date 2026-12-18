#include "coacd_c.h"
#include "../src/decompose.h"
#include "../src/model_obj.h"
#include "../src/preprocess.h"

#include <cmath>
#include <limits>
#include <new>

static_assert(unsigned(coacd::CutX) == COACD_C_CUT_X &&
              unsigned(coacd::CutY) == COACD_C_CUT_Y &&
              unsigned(coacd::CutZ) == COACD_C_CUT_Z &&
              unsigned(coacd::CutAuto) == COACD_C_CUT_AUTO);

struct coacd_c_context {
    const coacd_c_search_config search;
    const coacd::PreparedMesh prepared;
    coacd::CutCache cuts;
};

namespace {
constexpr const char *preprocess_modes[] = {"auto", "on", "off"};
constexpr const char *approximation_modes[] = {"ch", "box"};
constexpr uint32_t run_flags = COACD_C_RUN_REAL_METRIC | COACD_C_RUN_MERGE |
                               COACD_C_RUN_DECIMATE | COACD_C_RUN_EXTRUDE;
constexpr size_t core_index_limit = std::numeric_limits<int>::max();
constexpr double float_limit = std::numeric_limits<float>::max();

const char *validate_preprocess(int32_t preprocess, int32_t resolution) {
    if (preprocess < COACD_C_PREPROCESS_AUTO || preprocess > COACD_C_PREPROCESS_OFF)
        return "Invalid preprocessing settings.";
    return coacd::PreprocessSettingsError(preprocess_modes[preprocess], resolution);
}

bool valid_axes(uint32_t axes) {
    return axes && !(axes & ~uint32_t(COACD_C_CUT_AUTO));
}

const char *validate_settings(const coacd_c_settings &s) {
    if (!(s.threshold > 0 && s.threshold <= 1) || s.max_hulls < 1 || s.max_vertices < 4 ||
        !valid_axes(s.cut_axes)) return "Invalid decomposition settings.";
    return validate_preprocess(s.preprocess, s.prep_resolution);
}

const char *validate_search(const coacd_c_search_config &s) {
    if (!std::isfinite(s.volume_weight) || s.volume_weight < 0 || s.sample_resolution <= 0 ||
        s.mcts_nodes <= 0 || s.mcts_iterations <= 0 || s.mcts_depth <= 0 ||
        s.approximation < COACD_C_APPROX_HULL || s.approximation > COACD_C_APPROX_BOX ||
        !valid_axes(s.cut_axes) || (s.pca != 0 && s.pca != 1) ||
        (s.pca && s.cut_axes != COACD_C_CUT_AUTO)) return "Invalid search configuration.";
    return nullptr;
}

const char *validate_run(const coacd_c_run_params &run) {
    if (!std::isfinite(run.threshold) || !(run.threshold > 0) ||
        (!(run.flags & COACD_C_RUN_REAL_METRIC) && run.threshold > 1) ||
        !std::isfinite(run.extrude_margin) || run.extrude_margin < 0 ||
        run.max_hulls < -1 || ((run.flags & COACD_C_RUN_DECIMATE) && run.max_vertices < 4) ||
        (run.flags & ~run_flags)) return "Invalid run parameters.";
    return nullptr;
}

const char *build_mesh(coacd::Mesh &mesh, const float *xyz, size_t point_count,
                       const uint32_t *indices, size_t index_count) {
    if (!xyz || point_count < 4 || point_count > core_index_limit / 3 ||
        point_count > SIZE_MAX / (3 * sizeof(float)) ||
        !indices || index_count < 3 || index_count % 3 ||
        index_count > core_index_limit || index_count > SIZE_MAX / sizeof(uint32_t)) {
        return "Invalid mesh arrays or counts.";
    }

    mesh.vertices.reserve(point_count);
    for (size_t i = 0; i < point_count; ++i) {
        const float *p = xyz + 3 * i;
        if (!std::isfinite(p[0]) || !std::isfinite(p[1]) || !std::isfinite(p[2]))
            return "Mesh contains a nonfinite point.";
        mesh.vertices.push_back({p[0], p[1], p[2]});
    }

    mesh.indices.reserve(index_count / 3);
    for (size_t i = 0; i < index_count; i += 3) {
        const uint32_t a = indices[i], b = indices[i + 1], c = indices[i + 2];
        if (a >= point_count || b >= point_count || c >= point_count)
            return "Triangle index is out of range.";
        const auto &p = mesh.vertices[a], &q = mesh.vertices[b], &r = mesh.vertices[c];
        const double x = q[0] - p[0], y = q[1] - p[1], z = q[2] - p[2];
        const double u = r[0] - p[0], v = r[1] - p[1], w = r[2] - p[2];
        if (y * w == z * v && z * u == x * w && x * v == y * u)
            return "Mesh contains a degenerate triangle.";
        mesh.indices.push_back({int(a), int(b), int(c)});
    }
    return nullptr;
}

const char *validate_output(const coacd_c_result *result) {
    if (!result || !result->hulls || !result->xyz ||
        result->hull_capacity > SIZE_MAX / sizeof(coacd_c_hull) ||
        result->point_capacity > SIZE_MAX / (3 * sizeof(float))) {
        return "Invalid decomposition output buffers.";
    }
    return nullptr;
}

coacd::Params make_params(const coacd_c_search_config &search, const coacd_c_run_params &run) {
    coacd::Params p;
    p.threshold = run.threshold;
    p.real_metric = (run.flags & COACD_C_RUN_REAL_METRIC) != 0;
    p.merge = (run.flags & COACD_C_RUN_MERGE) != 0;
    p.decimate = (run.flags & COACD_C_RUN_DECIMATE) != 0;
    p.extrude = (run.flags & COACD_C_RUN_EXTRUDE) != 0;
    p.extrude_margin = run.extrude_margin;
    p.max_convex_hull = run.max_hulls;
    p.max_ch_vertex = run.max_vertices;
    p.rv_k = search.volume_weight;
    p.resolution = search.sample_resolution;
    p.mcts_nodes = search.mcts_nodes;
    p.mcts_iteration = search.mcts_iterations;
    p.mcts_max_depth = search.mcts_depth;
    p.apx_mode = approximation_modes[search.approximation];
    p.cut_axes = search.cut_axes;
    p.seed = search.seed;
    p.pca = search.pca != 0;
    return p;
}

const char *copy_hulls(const std::vector<coacd::Model> &parts, coacd_c_result &result,
                       size_t hull_limit = SIZE_MAX, size_t vertex_limit = SIZE_MAX) {
    if (parts.empty() || parts.size() > hull_limit)
        return "CoACD returned no hulls or exceeded the hull limit.";
    if (parts.size() > result.hull_capacity)
        return "Insufficient hull capacity.";

    // Validate all output before writing into caller storage.
    size_t total = 0;
    for (const auto &part : parts) {
        const size_t count = part.points.size();
        if (count < 4 || count > vertex_limit)
            return "CoACD returned an invalid hull vertex count.";
        if (count > result.point_capacity - total)
            return "Insufficient point capacity.";
        total += count;
        for (const auto &point : part.points)
            for (double v : point)
                if (!(v >= -float_limit && v <= float_limit))
                    return "CoACD returned an invalid hull point.";
    }

    size_t offset = 0;
    for (size_t i = 0; i < parts.size(); ++i) {
        const auto &vertices = parts[i].points;
        result.hulls[i] = {offset, vertices.size()};
        for (const auto &point : vertices) {
            for (size_t axis = 0; axis < 3; ++axis)
                result.xyz[3 * offset + axis] = float(point[axis]);
            ++offset;
        }
    }
    result.hull_count = parts.size();
    result.point_count = total;
    return nullptr;
}
}

extern "C" {
coacd_c_settings coacd_c_defaults(void) {
    return {0.12, 8, 32, COACD_C_PREPROCESS_AUTO, 50, COACD_C_CUT_AUTO, 0};
}

const char *coacd_c_generate(const coacd_c_settings *settings, const float *xyz, size_t point_count,
                             const uint32_t *indices, size_t index_count, coacd_c_result *result) {
    if (!settings) return "Missing decomposition settings.";
    if (const char *issue = validate_settings(*settings)) return issue;
    if (const char *issue = validate_output(result)) return issue;

    try {
        coacd::Mesh mesh;
        if (const char *issue = build_mesh(mesh, xyz, point_count, indices, index_count)) return issue;
        const auto &s = *settings;
        auto search = coacd_c_config_defaults().search;
        search.seed = s.seed;
        search.cut_axes = s.cut_axes;
        auto run = coacd_c_run_defaults();
        run.threshold = s.threshold;
        run.max_hulls = s.max_hulls;
        run.max_vertices = s.max_vertices;
        auto p = make_params(search, run);
        p.preprocess_mode = preprocess_modes[s.preprocess];
        p.prep_resolution = s.prep_resolution;
        std::vector<coacd::Model> parts;
        coacd::DecomposeModels(mesh, p, nullptr, nullptr, parts);
        return copy_hulls(parts, *result, size_t(s.max_hulls), size_t(s.max_vertices));
    } catch (const coacd::MeshPreparationError &error) {
        return error.what();
    } catch (const std::bad_alloc &) {
        return "CoACD exhausted memory.";
    } catch (...) {
        return "CoACD could not decompose the mesh.";
    }
}

coacd_c_config coacd_c_config_defaults(void) {
    return {{0.3, 2000, 20, 150, 3, COACD_C_APPROX_HULL, COACD_C_CUT_AUTO, 0, 0},
            COACD_C_PREPROCESS_AUTO, 50};
}

coacd_c_run_params coacd_c_run_defaults(void) {
    return {0.12, 0.01, 8, 32, COACD_C_RUN_MERGE | COACD_C_RUN_DECIMATE};
}

const char *coacd_c_context_create(const coacd_c_config *config, const float *xyz, size_t point_count,
                                   const uint32_t *indices, size_t index_count, coacd_c_context **out_context) {
    if (!config || !out_context) return "Missing context configuration or output pointer.";
    if (const char *issue = validate_preprocess(config->preprocess, config->prep_resolution)) return issue;
    if (const char *issue = validate_search(config->search)) return issue;

    try {
        coacd::Mesh mesh;
        if (const char *issue = build_mesh(mesh, xyz, point_count, indices, index_count)) return issue;
        *out_context = new coacd_c_context{config->search,
            coacd::PrepareMesh(mesh, preprocess_modes[config->preprocess], config->prep_resolution), {}};
        return nullptr;
    } catch (const coacd::MeshPreparationError &error) {
        return error.what();
    } catch (const std::bad_alloc &) {
        return "CoACD exhausted memory.";
    } catch (...) {
        return "CoACD could not prepare the mesh.";
    }
}

const char *coacd_c_context_clone(const coacd_c_context *source, const coacd_c_search_config *search,
                                  coacd_c_context **out_context) {
    if (!source || !out_context) return "Missing source context or output pointer.";
    const auto &profile = search ? *search : source->search;
    if (const char *issue = validate_search(profile)) return issue;
    try {
        *out_context = new coacd_c_context{profile, source->prepared, {}};
        return nullptr;
    } catch (const std::bad_alloc &) {
        return "CoACD exhausted memory.";
    } catch (...) {
        return "CoACD could not copy the prepared mesh.";
    }
}

const char *coacd_c_context_run(coacd_c_context *context, const coacd_c_run_params *params,
                                coacd_c_result *result, coacd_c_cache_stats *stats) {
    if (!context || !params) return "Missing decomposition context or run parameters.";
    if (const char *issue = validate_run(*params)) return issue;
    if (const char *issue = validate_output(result)) return issue;

    try {
        auto p = make_params(context->search, *params);
        std::vector<coacd::Model> parts;
        coacd::DecomposeModels({}, p, &context->prepared, &context->cuts, parts);
        if (const char *issue = copy_hulls(parts, *result)) return issue;
        if (stats) {
            const auto &cuts = context->cuts;
            *stats = {cuts.searched, cuts.reused, cuts.partition_ms, cuts.finalize_ms};
        }
        return nullptr;
    } catch (const std::bad_alloc &) {
        context->cuts.nodes.clear();
        return "CoACD exhausted memory.";
    } catch (...) {
        context->cuts.nodes.clear();
        return "CoACD could not decompose the mesh.";
    }
}

void coacd_c_context_destroy(coacd_c_context *context) {
    delete context;
}
}
