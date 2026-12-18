#pragma once
#include <array>
#include <cstdint>
#include <string>
#include <string_view>
#include <vector>
#include "coacd_export.h"

namespace coacd {

struct Mesh {
  std::vector<std::array<double, 3>> vertices;
  std::vector<std::array<int, 3>> indices;
};

// Cache boundary before PCA and threshold-dependent search. With OpenVDB,
// auto checks then repairs rejected geometry; on forces repair. Off never repairs.
struct PreparedMesh {
  Mesh mesh;
  std::array<double, 6> asset_bounds;
  std::array<double, 6> search_bounds;
};
COACD_API PreparedMesh PrepareMesh(Mesh const &input, std::string preprocess, int prep_resolution);

// Part IDs are stable within one prepared mesh and one set of search settings.
inline constexpr int CutCacheLimit = 4096;
struct CachedCut {
  enum State : uint32_t { Unscored, Scored, NoCut, Split };
  State state = Unscored;
  double score = 0;
  std::array<double, 4> plane{};
  bool three_points = false;
  std::array<std::array<double, 3>, 3> plane_points{};
  std::array<int, 2> children{-1, -1};
};
// A conservative rectangular subset of settings that take the same geometry branches.
struct OutputRange {
  double threshold_begin = 0, threshold_end = 2; // [begin, end), normalized.
  int hull_min = 1, hull_max = INT32_MAX, vertex_min = 4, vertex_max = INT32_MAX;
};
struct CutCache {
  std::vector<CachedCut> nodes;
  OutputRange output;
  uint32_t searched = 0, reused = 0, partition_ms = 0, finalize_ms = 0;
};

// Workbench cut-plane normal mask. Auto preserves the upstream search order.
enum CutAxis : unsigned { CutX = 1, CutY = 2, CutZ = 4, CutAuto = CutX | CutY | CutZ };

// max_ch_vertex is a decimation target. Box mode emits eight vertices per
// nonempty box even at a lower target, which can change the box bounds.
COACD_API std::vector<Mesh> CoACD(Mesh const &input, double threshold = 0.05,
                        int max_convex_hull = -1, std::string preprocess = "auto",
                        int prep_resolution = 50, int sample_resolution = 2000,
                        int mcts_nodes = 20, int mcts_iteration = 150,
                        int mcts_max_depth = 3, bool pca = false,
                        bool merge = true, bool decimate = false, int max_ch_vertex = 256,
                        bool extrude = false, double extrude_margin = 0.01,
                        std::string apx_mode = "ch", unsigned int seed = 0,
                        bool real_metric = false, unsigned cut_axes = CutAuto,
                        PreparedMesh const *prepared = nullptr, CutCache *cuts = nullptr);
COACD_API void set_log_level(std::string_view level);

} // namespace coacd

extern "C" {

struct CoACD_Mesh {
  double *vertices_ptr;
  uint64_t vertices_count;
  int *triangles_ptr;
  uint64_t triangles_count;
};

struct CoACD_MeshArray {
  CoACD_Mesh *meshes_ptr;
  uint64_t meshes_count;
};

void COACD_API CoACD_freeMeshArray(CoACD_MeshArray arr);

constexpr int preprocess_auto = 0;
constexpr int preprocess_on = 1;
constexpr int preprocess_off = 2;

constexpr int apx_ch = 0;
constexpr int apx_box = 1; // Emits eight vertices per nonempty box.

CoACD_MeshArray COACD_API CoACD_run(CoACD_Mesh const &input, double threshold,
                                    int max_convex_hull, int preprocess_mode,
                                    int prep_resolution, int sample_resolution,
                                    int mcts_nodes, int mcts_iteration,
                                    int mcts_max_depth, bool pca, bool merge,
                                    bool decimate, int max_ch_vertex,
                                    bool extrude, double extrude_margin,
                                    int apx_mode, unsigned int seed,
                                    bool real_metric);

void COACD_API CoACD_setLogLevel(char const *level);
}
