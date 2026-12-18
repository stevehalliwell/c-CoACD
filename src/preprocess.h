#pragma once

#include <exception>
#include <string_view>

namespace coacd {
class Model;

class MeshPreparationError final : public std::exception {
public:
    explicit MeshPreparationError(const char *message) noexcept : message_(message) {}
    const char *what() const noexcept override { return message_; }
private:
    const char *message_;
};

const char *PreprocessSettingsError(std::string_view mode, int resolution) noexcept;
// Mesh is normalized; asset-space recovery bounds stay with the caller.
void PrepareModel(Model &mesh, std::string_view mode, int resolution);
#if defined(COACD_WITH_OPENVDB)
Model RepairMesh(const Model &mesh, int resolution);
#endif
}
