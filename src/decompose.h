#pragma once

#include "../public/coacd.h"

namespace coacd {
class Model;
class Params;

void DecomposeModels(const Mesh &input, Params &params, const PreparedMesh *prepared,
                     CutCache *cuts, std::vector<Model> &parts);

// Normalize threshold in place for real-metric mode. Caller validates options.
void RunDecomposition(const Mesh &input, Params &params, const PreparedMesh *prepared,
                      CutCache *cuts, std::vector<Mesh> &result);
}
