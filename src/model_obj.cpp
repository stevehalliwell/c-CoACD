#include <stdint.h>
#include "model_obj.h"
#include "process.h"
#include "deps_buffers.h"
#include "hull_workspace.h"
#ifdef COACD_EXPERIMENTAL_HULLS
#include "hull_experiment.h"
#include <chrono>
#endif

namespace coacd
{
#ifdef COACD_EXPERIMENTAL_HULLS
    thread_local hull_experiment::Selection hull_experiment::selection;

    class HullTimer {
        using Clock = std::chrono::steady_clock;
        hull_experiment::Work *work;
        Clock::time_point start;
    public:
        HullTimer(hull_experiment::Work &target, size_t input_points)
            : work(hull_experiment::selection.count ? &target : nullptr)
        {
            if (!work) return;
            ++work->calls;
            work->input_points += input_points;
            start = Clock::now();
        }
        ~HullTimer()
        {
            if (work) work->wall_ns += std::chrono::duration_cast<std::chrono::nanoseconds>(Clock::now() - start).count();
        }
    };

    static bool try_experimental_hull(hull_experiment::Slot &slot, deps_rows xyz, Model &hull)
    {
        using hull_experiment::Backend;
        const auto point_prefix = hull.points.size();
        const auto face_prefix = hull.triangles.size();
        auto points = deps_detail::output(hull.points);
        auto faces = deps_detail::output(hull.triangles);
        deps_status result = DEPS_ERROR;
        {
            HullTimer timer(slot.candidate, xyz.count);
            switch (slot.backend)
            {
                case Backend::baseline: return false;
                case Backend::box3d: result = deps_box3d_hull(xyz, &points, &faces); break;
                case Backend::qhull: result = deps_qhull_hull(xyz, &points, &faces); break;
                case Backend::convhull: result = deps_convhull_hull(xyz, &points, &faces); break;
            }
        }
        if (result == DEPS_NO_RESULT)
        {
            // Restore prefixes after a candidate declined a partially emitted hull.
            if (hull_experiment::selection.count) ++slot.declined;
            hull.points.resize(point_prefix);
            hull.triangles.resize(face_prefix);
            return false;
        }
        deps_detail::require(result);
        hull.points.resize(points.size);
        hull.triangles.resize(faces.size);
        return true;
    }
#endif

    void Model::ComputeAPX(Model &convex, const string &apx_mode, HullScratch &scratch)
    {
        // clean convex points and triangles
        convex.points.clear();
        convex.triangles.clear();

        if (apx_mode == "box")
            ComputeBOX(convex);
        else
            ComputeVCH(convex, scratch);
    }

    void Model::ComputeBOX(Model &convex)
    {
        // Finalization can pass temporary hulls without current search bounds.
        if (points.empty()) return;
        vec3d lo = points.front(), hi = lo;
        for (const auto &p : points)
            for (size_t axis = 0; axis < 3; ++axis)
            {
                lo[axis] = std::min(lo[axis], p[axis]);
                hi[axis] = std::max(hi[axis], p[axis]);
            }
        convex.points.push_back({hi[0], lo[1], hi[2]});
        convex.points.push_back({hi[0], hi[1], hi[2]});
        convex.points.push_back({lo[0], hi[1], hi[2]});
        convex.points.push_back({lo[0], lo[1], hi[2]});
        convex.points.push_back({hi[0], lo[1], lo[2]});
        convex.points.push_back({hi[0], hi[1], lo[2]});
        convex.points.push_back({lo[0], hi[1], lo[2]});
        convex.points.push_back({lo[0], lo[1], lo[2]});

        convex.triangles.push_back({0, 1, 3});
        convex.triangles.push_back({1, 2, 3});
        convex.triangles.push_back({1, 4, 5});
        convex.triangles.push_back({0, 4, 1});
        convex.triangles.push_back({6, 5, 4});
        convex.triangles.push_back({4, 7, 6});
        convex.triangles.push_back({3, 2, 6});
        convex.triangles.push_back({6, 7, 3});
        convex.triangles.push_back({1, 6, 2});
        convex.triangles.push_back({5, 6, 1});
        convex.triangles.push_back({0, 3, 4});
        convex.triangles.push_back({3, 7, 4});
    }

    deps_quickhull_workspace *QuickHullWorkspace::get_or_create()
    {
        if (!handle)
        {
            deps_quickhull_workspace *workspace;
            deps_detail::require(deps_quickhull_workspace_create(&workspace));
            handle.reset(workspace);
        }
        return handle.get();
    }

    static void compute_ordered_hull(deps_rows xyz, Model &convex, HullScratch &workspace)
    {
        if (!xyz.count) return;
        // Keep ordinary hull scratch across calls, not a large root hull's
        // backing during MCTS. Output storage is sized separately, after build.
        constexpr size_t retained_limit = 1024 * 1024;
        constexpr size_t initial_scratch_per_point = 128; // Initial reservation, not an edge bound.
        constexpr size_t limit = size_t(PTRDIFF_MAX);
        if (xyz.count > INT32_MAX / 6 || xyz.count > limit / initial_scratch_per_point) throw std::bad_alloc{};
        size_t requested = xyz.count * initial_scratch_per_point;
        HullScratch temporary;
        for (;;)
        {
            auto &slab = requested <= retained_limit ? workspace : temporary;
            if (slab.bytes < requested)
            {
                slab.storage.reset(new unsigned char[requested]);
                slab.bytes = requested;
            }
            deps_hull_counts counts;
            const auto status = deps_local_hull_prepare(xyz, slab.storage.get(), slab.bytes, &counts, nullptr);
            if (status == DEPS_OUT_OF_MEMORY && slab.bytes < limit)
            {
                requested = slab.bytes + std::min(slab.bytes, limit - slab.bytes);
                continue;
            }
            deps_detail::require(status);
            const size_t point_prefix = convex.points.size(), face_prefix = convex.triangles.size();
            if (counts.points > convex.points.max_size() - point_prefix ||
                counts.triangles > convex.triangles.max_size() - face_prefix) throw std::bad_alloc{};
            try
            {
                convex.points.resize(point_prefix + counts.points);
                convex.triangles.resize(face_prefix + counts.triangles);
                deps_output points{convex.points.data(), point_prefix, convex.points.size(), nullptr, nullptr};
                deps_output faces{convex.triangles.data(), face_prefix, convex.triangles.size(), nullptr, nullptr};
                deps_detail::require(deps_local_hull_emit(slab.storage.get(), slab.bytes, &points, &faces));
            }
            catch (...)
            {
                convex.points.resize(point_prefix);
                convex.triangles.resize(face_prefix);
                throw;
            }
            return;
        }
    }

    void Model::ComputeCH(Model &convex, QuickHullWorkspace &workspace)
    {
        convex.Clear();
#ifdef COACD_EXPERIMENTAL_HULLS
        auto &slot = hull_experiment::selection.trial;
        if (slot.backend != hull_experiment::Backend::baseline && try_experimental_hull(slot, deps_detail::borrow(points), convex))
            return;
#endif
        auto output_points = deps_detail::output(convex.points);
        auto output_faces = deps_detail::output(convex.triangles);
        const auto result = [&] {
#ifdef COACD_EXPERIMENTAL_HULLS
            HullTimer timer(slot.legacy, points.size());
#endif
            return deps_quickhull(deps_detail::borrow(points), workspace.get_or_create(), &output_points, &output_faces);
        }();
        if (result == DEPS_NO_RESULT)
        {
#ifdef COACD_EXPERIMENTAL_HULLS
            HullTimer timer(hull_experiment::selection.trial_ordered_fallback, points.size());
#endif
            compute_ordered_hull(deps_detail::borrow(points), convex, workspace.ordered);
            return;
        }
        deps_detail::require(result);
        convex.points.resize(output_points.size);
        convex.triangles.resize(output_faces.size);
    }

    void Model::ComputeVCH(Model &convex, HullScratch &scratch)
    {
        const auto xyz = deps_detail::borrow(points);
#ifdef COACD_EXPERIMENTAL_HULLS
        auto &slot = hull_experiment::selection.final;
        if (slot.backend != hull_experiment::Backend::baseline && try_experimental_hull(slot, xyz, convex))
            return;
        HullTimer timer(slot.legacy, xyz.count);
#endif
        compute_ordered_hull(xyz, convex, scratch);
    }

    void Model::AlignToPrincipalAxes()
    {
        for (int i = 0; i < (int)points.size(); i++)
        {
            barycenter[0] += points[i][0];
            barycenter[1] += points[i][1];
            barycenter[2] += points[i][2];
        }
        barycenter[0] /= (int)points.size();
        barycenter[1] /= (int)points.size();
        barycenter[2] /= (int)points.size();

        array<array<double, 3>, 3> covMat = {};
        double x, y, z;
        for (int i = 0; i < (int)points.size(); i++)
        {
            x = points[i][0] - barycenter[0];
            y = points[i][1] - barycenter[1];
            z = points[i][2] - barycenter[2];
            covMat[0][0] += x * x;
            covMat[1][1] += y * y;
            covMat[2][2] += z * z;
            covMat[0][1] += x * y;
            covMat[0][2] += x * z;
            covMat[1][2] += y * z;
        }
        covMat[0][0] /= (int)points.size();
        covMat[1][1] /= (int)points.size();
        covMat[2][2] /= (int)points.size();
        covMat[0][1] /= (int)points.size();
        covMat[0][2] /= (int)points.size();
        covMat[1][2] /= (int)points.size();
        covMat[1][0] = covMat[0][1];
        covMat[2][0] = covMat[0][2];
        covMat[2][1] = covMat[1][2];
        array<array<double, 3>, 3> D;
        Diagonalize(covMat, m_rot, D);
    }

    bool ComputeOverlapFace(Model &convex1, Model &convex2, Plane &plane)
    {
        bool flag;
        for (int i = 0; i < (int)convex1.triangles.size(); i++)
        {
            Plane p;
            vec3d p1, p2, p3;
            p1 = convex1.points[convex1.triangles[i][0]];
            p2 = convex1.points[convex1.triangles[i][1]];
            p3 = convex1.points[convex1.triangles[i][2]];
            double a = (p2[1] - p1[1]) * (p3[2] - p1[2]) - (p2[2] - p1[2]) * (p3[1] - p1[1]);
            double b = (p2[2] - p1[2]) * (p3[0] - p1[0]) - (p2[0] - p1[0]) * (p3[2] - p1[2]);
            double c = (p2[0] - p1[0]) * (p3[1] - p1[1]) - (p2[1] - p1[1]) * (p3[0] - p1[0]);
            p.a = a / sqrt(pow(a, 2) + pow(b, 2) + pow(c, 2));
            p.b = b / sqrt(pow(a, 2) + pow(b, 2) + pow(c, 2));
            p.c = c / sqrt(pow(a, 2) + pow(b, 2) + pow(c, 2));
            p.d = 0 - (p.a * p1[0] + p.b * p1[1] + p.c * p1[2]);

            short side1 = 0;
            for (int j = 0; j < (int)convex1.points.size(); j++)
            {
                short s = p.Side(convex1.points[j], 1e-8);
                if (s != 0)
                {
                    side1 = s;
                    flag = 1;
                    break;
                }
            }

            for (int j = 0; j < (int)convex2.points.size(); j++)
            {
                short s = p.Side(convex2.points[j], 1e-8);
                if (!flag || s == side1)
                {
                    flag = 0;
                    break;
                }
            }
            if (flag)
            {
                plane = p;
                return true;
            }
        }
        return false;
    }

    void Model::ExtractPointSet(vector<vec3d> &samples, vector<int> &sample_tri_ids, size_t resolution)
    {
        if (resolution == 0)
            return;
        double aObj = 0;
        for (int i = 0; i < (int)triangles.size(); i++)
        {
            aObj += Area(points[triangles[i][0]], points[triangles[i][1]], points[triangles[i][2]]);
        }

        resolution = size_t(max(1000, int(resolution * aObj)));

        for (int i = 0; i < (int)triangles.size(); i++)
        {
            double area = Area(points[triangles[i][0]], points[triangles[i][1]], points[triangles[i][2]]);
            int N;
            if ((size_t)triangles.size() > resolution && resolution)
                N = max(int(i % ((int)triangles.size() / resolution) == 0), int(resolution / aObj * area));
            else
                N = max(int(i % 2 == 0), int(resolution / aObj * area));

            std::uniform_int_distribution<int> seeder(0, 1000);
            int seed = seeder(coacd::random_engine);
            float r[2];
            for (int k = 0; k < N; k++)
            {
                double a, b;
                if (k % 3 == 0)
                {
                    std::uniform_real_distribution<double> uniform(0.0, 1.0);
                    //// random sample
                    a = uniform(coacd::random_engine);
                    b = uniform(coacd::random_engine);
                }
                else
                {
                    if (deps_sobol_next(&seed, r) != DEPS_OK)
                        throw std::runtime_error("SEED too large");
                    a = r[0];
                    b = r[1];
                }

                vec3d v;
                v[0] = (1 - sqrt(a)) * points[triangles[i][0]][0] + (sqrt(a) * (1 - b)) * points[triangles[i][1]][0] + b * sqrt(a) * points[triangles[i][2]][0];
                v[1] = (1 - sqrt(a)) * points[triangles[i][0]][1] + (sqrt(a) * (1 - b)) * points[triangles[i][1]][1] + b * sqrt(a) * points[triangles[i][2]][1];
                v[2] = (1 - sqrt(a)) * points[triangles[i][0]][2] + (sqrt(a) * (1 - b)) * points[triangles[i][1]][2] + b * sqrt(a) * points[triangles[i][2]][2];
                samples.push_back(v);
                sample_tri_ids.push_back(i);
            }
        }
    }

    void MergeMesh(const Model &mesh1, const Model &mesh2, Model &merge)
    {
        // Output is distinct from both inputs. Keep its capacity for the next pair.
        merge.Clear();
        merge.points.insert(merge.points.end(), mesh1.points.begin(), mesh1.points.end());
        merge.points.insert(merge.points.end(), mesh2.points.begin(), mesh2.points.end());
        merge.triangles.insert(merge.triangles.end(), mesh1.triangles.begin(), mesh1.triangles.end());
        int N = mesh1.points.size();
        for (int i = 0; i < (int)mesh2.triangles.size(); i++)
            merge.triangles.push_back({mesh2.triangles[i][0] + N, mesh2.triangles[i][1] + N, mesh2.triangles[i][2] + N});
    }

    /////////// IO /////////////

    bool Model::LoadOBJ(const string &fileName)
    {
        const unsigned int BufferSize = 1024;
        FILE *fid = fopen(fileName.c_str(), "r");

        if (fid)
        {
            char buffer[BufferSize];
            int ip[4];
            double x[3];
            char *pch;
            char *str;
            double x_min = INF, x_max = -INF, y_min = INF, y_max = -INF, z_min = INF, z_max = -INF;
            while (!feof(fid))
            {
                if (!fgets(buffer, BufferSize, fid))
                {
                    break;
                }
                else if (buffer[0] == 'v')
                {
                    if (buffer[1] == ' ')
                    {
                        str = buffer + 2;
                        for (int k = 0; k < 3; ++k)
                        {
                            pch = strtok(str, " ");
                            if (pch)
                                x[k] = (double)atof(pch);
                            else
                            {
                                return false;
                            }
                            str = NULL;
                        }
                        points.push_back({x[0], x[1], x[2]});

                        x_min = min(x_min, x[0]);
                        x_max = max(x_max, x[0]);
                        y_min = min(y_min, x[1]);
                        y_max = max(y_max, x[1]);
                        z_min = min(z_min, x[2]);
                        z_max = max(z_max, x[2]);
                    }
                }
                else if (buffer[0] == 'f')
                {

                    pch = str = buffer + 2;
                    int k = 0;
                    while (pch)
                    {
                        pch = strtok(str, " ");
                        if (pch && *pch != '\n')
                        {
                            if (atoi(pch) == 0)
                                continue;
                            ip[k++] = (unsigned int)atoi(pch) - 1;
                        }
                        else
                        {
                            break;
                        }
                        str = NULL;
                    }
                    if (k == 3)
                    {
                        triangles.push_back({ip[0], ip[1], ip[2]});
                    }
                    else if (k == 4)
                    {
                        triangles.push_back({ip[0], ip[1], ip[2]});
                        triangles.push_back({ip[0], ip[2], ip[3]});
                    }
                }
            }

            bbox[0] = x_min;
            bbox[1] = x_max;
            bbox[2] = y_min;
            bbox[3] = y_max;
            bbox[4] = z_min;
            bbox[5] = z_max;

            fclose(fid);
        }
        else
        {
            logger::error("Open File Error!");
            return false;
        }
        return true;
    }

    bool Model::Load(vector<vec3d> vertices, vector<vec3i> face_indices)
    {
        double x_min = INF, x_max = -INF, y_min = INF, y_max = -INF, z_min = INF, z_max = -INF;
        for (int i = 0; i < (int)vertices.size(); ++i)
        {
            points.push_back({vertices[i][0], vertices[i][1], vertices[i][2]});

            x_min = min(x_min, vertices[i][0]);
            x_max = max(x_max, vertices[i][0]);
            y_min = min(y_min, vertices[i][1]);
            y_max = max(y_max, vertices[i][1]);
            z_min = min(z_min, vertices[i][2]);
            z_max = max(z_max, vertices[i][2]);
        }

        bbox[0] = x_min;
        bbox[1] = x_max;
        bbox[2] = y_min;
        bbox[3] = y_max;
        bbox[4] = z_min;
        bbox[5] = z_max;

        for (int i = 0; i < (int)face_indices.size(); ++i)
        {
            triangles.push_back({face_indices[i][0], face_indices[i][1], face_indices[i][2]});
        }

        return true;
    }

    array<array<double, 3>, 3> Model::PCA()
    {
        AlignToPrincipalAxes();
        double x_min = INF, x_max = -INF, y_min = INF, y_max = -INF, z_min = INF, z_max = -INF;
        for (int i = 0; i < (int)points.size(); i++)
        {
            double x = points[i][0];
            double y = points[i][1];
            double z = points[i][2];
            points[i][0] = m_rot[0][0] * x + m_rot[1][0] * y + m_rot[2][0] * z;
            points[i][1] = m_rot[0][1] * x + m_rot[1][1] * y + m_rot[2][1] * z;
            points[i][2] = m_rot[0][2] * x + m_rot[1][2] * y + m_rot[2][2] * z;

            x_min = min(x_min, points[i][0]);
            x_max = max(x_max, points[i][0]);
            y_min = min(y_min, points[i][1]);
            y_max = max(y_max, points[i][1]);
            z_min = min(z_min, points[i][2]);
            z_max = max(z_max, points[i][2]);
        }

        bbox[0] = x_min;
        bbox[1] = x_max;
        bbox[2] = y_min;
        bbox[3] = y_max;
        bbox[4] = z_min;
        bbox[5] = z_max;

        return m_rot;
    }

    vector<double> Model::Normalize()
    {
        double m_len;
        double m_Xmid, m_Ymid, m_Zmid;
        double x_min = bbox[0], x_max = bbox[1], y_min = bbox[2], y_max = bbox[3], z_min = bbox[4], z_max = bbox[5];

        m_len = max(max(x_max - x_min, y_max - y_min), z_max - z_min);
        m_Xmid = (x_max + x_min) / 2;
        m_Ymid = (y_max + y_min) / 2;
        m_Zmid = (z_max + z_min) / 2;

        for (int i = 0; i < (int)points.size(); i++)
        {
            vec3d tmp = {2.0 * (points[i][0] - m_Xmid) / m_len,
                         2.0 * (points[i][1] - m_Ymid) / m_len,
                         2.0 * (points[i][2] - m_Zmid) / m_len};
            points[i] = tmp;
        }
        double x_len = bbox[1] - bbox[0], y_len = bbox[3] - bbox[2], z_len = bbox[5] - bbox[4];
        bbox[0] = -x_len / m_len;
        bbox[1] = x_len / m_len;
        bbox[2] = -y_len / m_len;
        bbox[3] = y_len / m_len;
        bbox[4] = -z_len / m_len;
        bbox[5] = z_len / m_len;

        return vector<double> {x_min, x_max, y_min, y_max, z_min, z_max};
    }

    void Model::Recover(vector<double> _bbox)
    {
        double m_len;
        double m_Xmid, m_Ymid, m_Zmid;
        double x_min = _bbox[0], x_max = _bbox[1], y_min = _bbox[2], y_max = _bbox[3], z_min = _bbox[4], z_max = _bbox[5];

        m_len = max(max(x_max - x_min, y_max - y_min), z_max - z_min);
        m_Xmid = (x_max + x_min) / 2;
        m_Ymid = (y_max + y_min) / 2;
        m_Zmid = (z_max + z_min) / 2;

        for (int i = 0; i < (int)points.size(); i++)
            points[i] = {points[i][0] / 2 * m_len + m_Xmid,
                         points[i][1] / 2 * m_len + m_Ymid,
                         points[i][2] / 2 * m_len + m_Zmid};

        std::copy(_bbox.begin(), _bbox.end(), bbox);
    }

    void Model::RevertPCA(array<array<double, 3>, 3> rot)
    {
        for (int i = 0; i < (int)points.size(); i++)
        {
            double x = points[i][0];
            double y = points[i][1];
            double z = points[i][2];
            points[i][0] = rot[0][0] * x + rot[0][1] * y + rot[0][2] * z;
            points[i][1] = rot[1][0] * x + rot[1][1] * y + rot[1][2] * z;
            points[i][2] = rot[2][0] * x + rot[2][1] * y + rot[2][2] * z;
        }
    }

    void Model::Clear()
    {
        points.clear();
        triangles.clear();
    }

    void Model::SaveOBJ(const string &filename)
    {
        std::ofstream os(filename);
        for (int i = 0; i < (int)points.size(); ++i)
        {
            os << "v " << points[i][0] << " " << points[i][1] << " " << points[i][2] << "\n";
        }
        for (int i = 0; i < (int)triangles.size(); ++i)
        {
            os << "f " << triangles[i][0] + 1 << " " << triangles[i][1] + 1 << " " << triangles[i][2] + 1 << "\n";
        }
        os.close();
    }

    double MeshVolume(Model &mesh)
    {
        double volume = 0;
        for (int i = 0; i < (int)mesh.triangles.size(); i++)
        {
            int idx0 = mesh.triangles[i][0], idx1 = mesh.triangles[i][1], idx2 = mesh.triangles[i][2];
            volume += Volume(mesh.points[idx0], mesh.points[idx1], mesh.points[idx2]);
        }
        return volume;
    }

    void RecoverParts(vector<Model> &meshes, vector<double> bbox, array<array<double, 3>, 3> rot, Params &params)
    {
        for (int i = 0; i < (int)meshes.size(); i++)
        {
            if (params.pca)
                meshes[i].RevertPCA(rot);
            meshes[i].Recover(bbox);
        }
    }
}
