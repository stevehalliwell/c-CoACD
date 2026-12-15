#pragma once

#include "../public/coacd.h"

namespace coacd {
class Params;

// Normalize threshold in place for real-metric mode. Caller validates options.
void RunDecomposition(const Mesh &input, Params &params, const PreparedMesh *prepared,
                      CutCache *cuts, std::vector<Mesh> &result);
}
