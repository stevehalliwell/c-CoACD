#include "preprocess.h"
#include "process.h"
#include "logger.h"

namespace coacd {
const char *PreprocessSettingsError(std::string_view mode, int resolution) noexcept {
    if ((mode != "auto" && mode != "on" && mode != "off") || resolution < 5 || resolution > 1000)
        return "Invalid preprocessing settings.";
#if !defined(COACD_WITH_OPENVDB)
    if (mode == "on") return "This CoACD build does not support mesh preprocessing.";
#endif
    return nullptr;
}

void PrepareModel(Model &mesh, std::string_view mode, int resolution) {
    if (const char *issue = PreprocessSettingsError(mode, resolution))
        throw MeshPreparationError(issue);
    if (mesh.points.size() < 4 || mesh.triangles.empty())
        throw MeshPreparationError("Invalid mesh arrays or counts.");
    for (const auto &p : mesh.points)
        if (!std::isfinite(p[0]) || !std::isfinite(p[1]) || !std::isfinite(p[2]))
            throw MeshPreparationError("Mesh contains a nonfinite normalized point.");
    for (const auto &tri : mesh.triangles)
        for (const int i : tri)
            if (i < 0 || size_t(i) >= mesh.points.size())
                throw MeshPreparationError("Triangle index is out of range.");

    if (mode != "on") {
        const auto check = QualifyMesh(mesh);
        if (check == MeshQualification::pass) return;
        const char *issue = check == MeshQualification::self_intersection
            ? "Mesh self-intersects." : "Mesh is not a closed, consistently wound 2-manifold.";
        logger::warn(issue);
#if defined(COACD_WITH_OPENVDB)
        if (mode != "auto") throw MeshPreparationError(issue);
#else
        throw MeshPreparationError(issue);
#endif
    }

#if defined(COACD_WITH_OPENVDB)
    auto repaired = RepairMesh(mesh, resolution);
    if (QualifyMesh(repaired) != MeshQualification::pass)
        throw MeshPreparationError("OpenVDB repair did not produce a closed, non-self-intersecting manifold.");
    mesh = std::move(repaired);
#endif
}
}
