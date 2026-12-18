#include "preprocess.h"
#include "logger.h"
#include "model_obj.h"

#include <openvdb/openvdb.h>
#include <openvdb/tools/MeshToVolume.h>
#include <openvdb/tools/VolumeToMesh.h>

#include <algorithm>
#include <chrono>
#include <cmath>
#include <limits>
#include <stdexcept>

namespace coacd {
Model RepairMesh(const Model &mesh, int resolution) {
    const auto start = std::chrono::steady_clock::now();
    logger::info("OpenVDB repair: resolution", resolution);
    openvdb::initialize();
    const double scale = resolution;
    openvdb::DoubleGrid::Ptr grid;
    {
        std::vector<openvdb::Vec3s> points;
        std::vector<openvdb::Vec3I> triangles;
        points.reserve(mesh.points.size());
        triangles.reserve(mesh.triangles.size());
        for (const auto &p : mesh.points)
            points.emplace_back(float(p[0] * scale), float(p[1] * scale), float(p[2] * scale));
        for (const auto &t : mesh.triangles)
            triangles.emplace_back(t[0], t[1], t[2]);
        const auto transform = openvdb::math::Transform::createLinearTransform();
        // Restore the historical CoACD narrow band and surface isovalue.
        grid = openvdb::tools::meshToSignedDistanceField<openvdb::DoubleGrid>(
            *transform, points, triangles, {}, 3.0f, 3.0f);
    }

    std::vector<openvdb::Vec3s> points;
    std::vector<openvdb::Vec3I> triangles;
    std::vector<openvdb::Vec4I> quads;
    openvdb::tools::volumeToMesh(*grid, points, triangles, quads, 0.55);
    grid.reset();
    if (points.size() < 4 || (triangles.empty() && quads.empty()))
        throw MeshPreparationError("OpenVDB repair produced no usable surface.");
    constexpr size_t face_limit = size_t(std::numeric_limits<int>::max()) / 3;
    if (points.size() > size_t(std::numeric_limits<int>::max()) || triangles.size() > face_limit ||
        quads.size() > (face_limit - triangles.size()) / 2)
        throw std::length_error("OpenVDB repair exceeded mesh size limits.");

    Model repaired;
    repaired.points.reserve(points.size());
    repaired.triangles.reserve(triangles.size() + 2 * quads.size());
    for (int axis = 0; axis < 3; ++axis) {
        repaired.bbox[axis * 2] = std::numeric_limits<double>::infinity();
        repaired.bbox[axis * 2 + 1] = -std::numeric_limits<double>::infinity();
    }
    for (const auto &p : points) {
        const vec3d position{p[0] / scale, p[1] / scale, p[2] / scale};
        for (int axis = 0; axis < 3; ++axis) {
            const double v = position[axis];
            if (!std::isfinite(v)) throw MeshPreparationError("OpenVDB repair produced a nonfinite point.");
            repaired.bbox[axis * 2] = std::min(repaired.bbox[axis * 2], v);
            repaired.bbox[axis * 2 + 1] = std::max(repaired.bbox[axis * 2 + 1], v);
        }
        repaired.points.push_back(position);
    }
    auto append = [&](openvdb::Index32 a, openvdb::Index32 b, openvdb::Index32 c) {
        if (a >= points.size() || b >= points.size() || c >= points.size())
            throw MeshPreparationError("OpenVDB repair produced an out-of-range triangle index.");
        repaired.triangles.push_back({int(a), int(b), int(c)});
    };
    for (const auto &t : triangles) append(t[0], t[2], t[1]);
    for (const auto &q : quads) {
        append(q[0], q[2], q[1]);
        append(q[0], q[3], q[2]);
    }
    const auto elapsed = std::chrono::duration_cast<std::chrono::milliseconds>(
        std::chrono::steady_clock::now() - start).count();
    logger::info("OpenVDB repair: points, triangles, ms", repaired.points.size(), repaired.triangles.size(), elapsed);
    return repaired;
}
}
