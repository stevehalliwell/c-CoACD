#include "clip.h"
#include "clip_vertex_table.h"
#include "process.h"
#include "deps_buffers.h"
#ifdef COACD_CAPTURE_CDT_CAPS
#include "bench/probes/cdt_cap_capture.h"
#endif
#include <cstdint>
#include <unordered_map>

namespace coacd
{
    namespace
    {
        // Each Clip owns one bump cursor. Destructors free overflow allocations;
        // scratch allocations are reclaimed together when the cursor goes away.
        class ClipArena final : public std::pmr::memory_resource
        {
        public:
            ClipArena(std::byte *buffer, std::size_t capacity) : buffer(buffer), capacity(capacity) {}

        private:
            void *do_allocate(std::size_t bytes, std::size_t alignment) override
            {
                void *start = buffer + used;
                std::size_t remaining = capacity - used;
                const std::size_t reserved = bytes == 0 ? 1 : bytes;
                if (std::align(alignment, reserved, start, remaining))
                {
                    used = capacity - remaining + reserved;
                    return start;
                }
                return std::pmr::new_delete_resource()->allocate(bytes, alignment);
            }

            void do_deallocate(void *ptr, std::size_t bytes, std::size_t alignment) override
            {
                const auto offset = reinterpret_cast<std::uintptr_t>(ptr) - reinterpret_cast<std::uintptr_t>(buffer);
                if (offset >= capacity)
                    std::pmr::new_delete_resource()->deallocate(ptr, bytes, alignment);
            }

            bool do_is_equal(const std::pmr::memory_resource &other) const noexcept override { return this == &other; }

            std::byte *const buffer;
            const std::size_t capacity;
            std::size_t used = 0;
        };
    }

    static bool CreatePlaneRotationMatrix(const std::pmr::vector<vec3d> &border, vec3d &T, double R[3][3], Plane &plane)
    {
        int idx0 = 0;
        int idx1;
        int idx2;
        bool flag = 0;

        for (int i = 1; i < (int)border.size(); i++)
        {
            double dist = sqrt(pow(border[idx0][0] - border[i][0], 2) + pow(border[idx0][1] - border[i][1], 2) + pow(border[idx0][2] - border[i][2], 2));
            if (dist > 0.01)
            {
                flag = 1;
                idx1 = i;
                break;
            }
        }
        if (!flag)
            return false;
        flag = 0;

        for (int i = 2; i < (int)border.size(); i++)
        {
            if (i == idx1)
                continue;
            vec3d p0 = border[idx0];
            vec3d p1 = border[idx1];
            vec3d p2 = border[i];
            vec3d AB, BC;
            AB[0] = p1[0] - p0[0];
            AB[1] = p1[1] - p0[1];
            AB[2] = p1[2] - p0[2];
            BC[0] = p2[0] - p1[0];
            BC[1] = p2[1] - p1[1];
            BC[2] = p2[2] - p1[2];

            double dot_product = AB[0] * BC[0] + AB[1] * BC[1] + AB[2] * BC[2];
            double res = dot_product / (sqrt(pow(AB[0], 2) + pow(AB[1], 2) + pow(AB[2], 2)) * sqrt(pow(BC[0], 2) + pow(BC[1], 2) + pow(BC[2], 2)));
            if (fabs(fabs(res) - 1) > 1e-6 && fabs(res) < INF) // AB not \\ BC, dot product != 1
            {
                flag = 1;
                idx2 = i;
                break;
            }
        }
        if (!flag)
            return false;

        double t0, t1, t2;
        vec3d p0 = border[idx0], p1 = border[idx1], p2 = border[idx2];
        vec3d normal = CalFaceNormal(p0, p1, p2);

        if (normal[0] * plane.a > 0 || normal[1] * plane.b > 0 || normal[2] * plane.c > 0)
        {
            p0 = border[idx2];
            p1 = border[idx1];
            p2 = border[idx0];
        }
        plane.pFlag = true;
        plane.p0 = p2;
        plane.p1 = p1;
        plane.p2 = p0;

        // translate to origin
        T = p0;

        // rotation matrix
        double eps = 0.0;
        R[0][0] = (p0[0] - p1[0]) / (sqrt(pow(p0[0] - p1[0], 2) + pow(p0[1] - p1[1], 2) + pow(p0[2] - p1[2], 2)) + eps);
        R[0][1] = (p0[1] - p1[1]) / (sqrt(pow(p0[0] - p1[0], 2) + pow(p0[1] - p1[1], 2) + pow(p0[2] - p1[2], 2)) + eps);
        R[0][2] = (p0[2] - p1[2]) / (sqrt(pow(p0[0] - p1[0], 2) + pow(p0[1] - p1[1], 2) + pow(p0[2] - p1[2], 2)) + eps);

        t0 = (p2[2] - p0[2]) * R[0][1] - (p2[1] - p0[1]) * R[0][2];
        t1 = (p2[0] - p0[0]) * R[0][2] - (p2[2] - p0[2]) * R[0][0];
        t2 = (p2[1] - p0[1]) * R[0][0] - (p2[0] - p0[0]) * R[0][1];
        R[2][0] = t0 / (sqrt(pow(t0, 2) + pow(t1, 2) + pow(t2, 2)) + eps);
        R[2][1] = t1 / (sqrt(pow(t0, 2) + pow(t1, 2) + pow(t2, 2)) + eps);
        R[2][2] = t2 / (sqrt(pow(t0, 2) + pow(t1, 2) + pow(t2, 2)) + eps);

        t0 = R[2][2] * R[0][1] - R[2][1] * R[0][2];
        t1 = R[2][0] * R[0][2] - R[2][2] * R[0][0];
        t2 = R[2][1] * R[0][0] - R[2][0] * R[0][1];
        R[1][0] = t0 / (sqrt(pow(t0, 2) + pow(t1, 2) + pow(t2, 2)) + eps);
        R[1][1] = t1 / (sqrt(pow(t0, 2) + pow(t1, 2) + pow(t2, 2)) + eps);
        R[1][2] = t2 / (sqrt(pow(t0, 2) + pow(t1, 2) + pow(t2, 2)) + eps);

        return true;
    }

    static short Triangulation(const std::pmr::vector<vec3d> &border, const std::pmr::vector<deps_edge> &border_edges,
                               std::pmr::vector<vec3i> &border_triangles, Plane &plane, ClipArena &arena)
    {
        double R[3][3];
        vec3d T;

        bool flag = CreatePlaneRotationMatrix(border, T, R, plane);
        if (!flag)
            return 1;

        std::pmr::vector<deps_xy> points(&arena);

        for (int i = 0; i < (int)border.size(); i++)
        {
            double x, y, z, px, py;
            x = border[i][0] - T[0];
            y = border[i][1] - T[1];
            z = border[i][2] - T[2];

            px = R[0][0] * x + R[0][1] * y + R[0][2] * z;
            py = R[1][0] * x + R[1][1] * y + R[1][2] * z;

            points.push_back({px, py});
        }

        auto triangles = deps_detail::output(border_triangles);
#ifdef COACD_CAPTURE_CDT_CAPS
        const size_t prefix = triangles.size;
#endif
        const auto result = deps_cdt_cap(points.data(), points.size(), border_edges.data(), border_edges.size(), &triangles);
#ifdef COACD_CAPTURE_CDT_CAPS
        if (result == DEPS_OK || result == DEPS_NO_RESULT)
            cdt_capture::record(points.data(), points.size(), border_edges.data(), border_edges.size(),
                                triangles, prefix, result);
#endif
        if (result == DEPS_NO_RESULT) return 2;
        deps_detail::require(result);
        border_triangles.resize(triangles.size);

        return 0;
    }

    static bool FaceOverlap(const std::pmr::vector<char> &overlap_map, vec3i triangle)
    {
        // Callers only pass triangles validated against the one-based border indices.
        return !overlap_map.empty() && (overlap_map[triangle[0]] || overlap_map[triangle[1]] || overlap_map[triangle[2]]);
    }

    // Border lookup is independent of edge direction; triangle winding is not.
    static std::uint64_t ClipEdgeKey(int a, int b)
    {
        const auto lo = static_cast<std::uint32_t>(min(a, b));
        const auto hi = static_cast<std::uint32_t>(max(a, b));
        return (std::uint64_t(lo) << 32) | hi;
    }

    struct CapEdge
    {
        int first_face = -1;
        int second_face = -1;
        unsigned char boundary = 0;
        bool ascending = false;
    };

    static void RemoveOutlierTriangles(const std::pmr::vector<vec3d> &border, const std::pmr::vector<vec3d> &overlap,
                                       const std::pmr::vector<deps_edge> &border_edges, const std::pmr::vector<vec3i> &border_triangles,
                                       int oriN, std::pmr::vector<int> &vertex_map, std::pmr::vector<vec3d> &final_border,
                                       std::pmr::vector<vec3i> &final_triangles, ClipArena &arena)
    {
        // Lookup only. Keep the original directed face records and BFS order.
        std::pmr::unordered_map<std::uint64_t, CapEdge> edges(&arena);
        auto is_frontier = [&](const deps_edge &edge) {
            const auto entry = edges.find(ClipEdgeKey(edge.first, edge.second));
            return entry != edges.end() && (entry->second.boundary == 1 || entry->second.boundary == 2);
        };
        std::pmr::vector<char> overlap_map(&arena);
        std::pmr::vector<char> add_vertex(border.size(), 0, &arena);
        std::pmr::vector<char> remove_map(border_triangles.size(), 0, &arena);

        if (!overlap.empty())
            overlap_map.resize(border.size() + 1);
        for (int i = 0; i < (int)overlap.size(); i++)
            for (int j = 0; j < (int)border.size(); j++)
                if (SamePointDetect(overlap[i], border[j]))
                    overlap_map[j + 1] = true;

        for (const auto &[from, to] : border_edges)
            edges[ClipEdgeKey(from, to)].boundary |= from < to ? 1 : from > to ? 2 : 3;

        int borderN = border.size();
        for (int i = 0; i < (int)border_triangles.size(); i++)
        {
            int v0, v1, v2;
            v0 = border_triangles[i][0];
            v1 = border_triangles[i][1];
            v2 = border_triangles[i][2];

            if (!(v0 >= 1 && v0 <= borderN && v1 >= 1 && v1 <= borderN && v2 >= 1 && v2 <= borderN)) // ignore points added by triangle
                continue;

            auto record_face = [&](int from, int to) {
                auto &edge = edges[ClipEdgeKey(from, to)];
                if (edge.boundary == 3) return;
                const bool ascending = from < to;
                if (edge.first_face != -1 && (from == to || edge.ascending != ascending))
                    edge.second_face = i;
                else
                {
                    // A repeated same-direction record overwrites the previous pair.
                    edge.ascending = ascending;
                    edge.first_face = i;
                    edge.second_face = -1;
                }
            };
            record_face(v0, v1);
            record_face(v1, v2);
            record_face(v2, v0);
        }

        struct DirectedEdge { int from, to; };
        std::pmr::vector<DirectedEdge> pending(&arena);
        // A face is marked before enqueue and contributes at most two edges.
        // Read seed edges in place; only generated edges need queue storage.
        if (!border_edges.empty() && border_triangles.size() <= pending.max_size() / 2)
            pending.reserve(2 * border_triangles.size());

        auto emit_face = [&](int face, DirectedEdge incoming, bool seed, bool flip) {
            if (face == -1 || remove_map[face]) return;
            const auto &triangle = border_triangles[face];
            if (seed && FaceOverlap(overlap_map, triangle)) return;
            remove_map[face] = true;
            final_triangles.push_back(triangle);
            for (int vertex : triangle) add_vertex[vertex - 1] = true;

            auto enqueue = [&](int from, int to) {
                if (flip) std::swap(from, to);
                if (!seed || !is_frontier({from, to})) pending.push_back({from, to});
            };
            const auto [a, b, c] = triangle;
            if (c != incoming.from && c != incoming.to) { enqueue(b, c); enqueue(c, a); }
            else if (b != incoming.from && b != incoming.to) { enqueue(b, c); enqueue(a, b); }
            else if (a != incoming.from && a != incoming.to) { enqueue(a, b); enqueue(c, a); }
        };

        for (const auto &[from, to] : border_edges)
        {
            const auto &edge = edges.find(ClipEdgeKey(from, to))->second; // recorded above
            if (edge.first_face == -1) continue;
            const bool reverse = from == to || edge.ascending != (from < to);
            const int discard = reverse ? edge.second_face : edge.first_face;
            if (discard != -1) remove_map[discard] = true;
            emit_face(reverse ? edge.first_face : edge.second_face, {from, to}, true, !reverse);
        }
        for (std::size_t head = 0; head < pending.size(); ++head)
        {
            const DirectedEdge next = pending[head];
            const auto entry = edges.find(ClipEdgeKey(next.from, next.to));
            if (entry == edges.end()) continue;
            emit_face(entry->second.first_face, next, false, false);
            emit_face(entry->second.second_face, next, false, false);
        }

        // Border indices are dense and one-based; keep zero for removed points.
        vertex_map.resize(border.size() + 1);
        int index = 0;
        for (int i = 0; i < (int)border.size(); i++)
        {
            if (i < oriN || add_vertex[i] == true)
            {
                final_border.push_back(border[i]);
                vertex_map[i + 1] = ++index;
            }
        }
    }

    static int InternBorderCoordinate(std::pmr::vector<vec3d> &border, const vec3d &point)
    {
        for (int i = 0; i < (int)border.size(); ++i)
        {
            if (fabs(border[i][0] - point[0]) < 1e-4 && fabs(border[i][1] - point[1]) < 1e-4 &&
                fabs(border[i][2] - point[2]) < 1e-4)
                return i;
        }
        const int index = (int)border.size();
        border.push_back(point);
        return index;
    }

    static int InternBorderPoint(std::pmr::unordered_map<std::uint64_t, int> &indices, std::uint64_t key,
                                 std::pmr::vector<vec3d> &border, const vec3d &point)
    {
        const auto [entry, inserted] = indices.try_emplace(key, -1);
        if (inserted) entry->second = InternBorderCoordinate(border, point);
        return entry->second;
    }

    struct ClipVertexLookup
    {
        clip_vertex_table table{};
        std::pmr::vector<clip_vertex_slot> backing;
    };

    static int InternBorderPoint(ClipVertexLookup &indices, int vertex,
                                 std::pmr::vector<vec3d> &border, const vec3d &point)
    {
        assert(vertex >= 0);
        auto *slot = clip_vertex_claim(&indices.table, static_cast<std::uint32_t>(vertex));
        if (!slot)
        {
            auto &old = indices.backing;
            if (old.size() > old.max_size() / 2) throw std::bad_alloc{};
            std::pmr::vector<clip_vertex_slot> next(old.empty() ? 4 : old.size() * 2, old.get_allocator());
            if (!clip_vertex_rehash(&indices.table, next.data(), next.size())) throw std::bad_alloc{};
            old.swap(next);
            slot = clip_vertex_claim(&indices.table, static_cast<std::uint32_t>(vertex));
            if (!slot) throw std::bad_alloc{};
        }
        if (slot->border < 0) slot->border = InternBorderCoordinate(border, point);
        return slot->border;
    }

    bool Clip(const Model &mesh, Model &pos, Model &neg, Plane &plane, ClipScratch &scratch)
    {
        if (!scratch.buffer)
            scratch.buffer = std::make_unique_for_overwrite<std::byte[]>(ClipScratch::Capacity);
        ClipArena arena(scratch.buffer.get(), ClipScratch::Capacity);
        std::pmr::vector<vec3d> border(&arena), overlap(&arena), final_border(&arena);
        std::pmr::vector<vec3i> border_triangles(&arena), final_triangles(&arena);
        std::pmr::vector<deps_edge> border_edges(&arena);
        std::pmr::vector<int> border_map(&arena);

        const int N = (int)mesh.points.size();
        std::pmr::vector<bool> pos_map(N, false, &arena), neg_map(N, false, &arena);

        std::pmr::unordered_map<std::uint64_t, int> edge_map(&arena);
        ClipVertexLookup vertex_map{{}, std::pmr::vector<clip_vertex_slot>(&arena)};

        for (int i = 0; i < (int)mesh.triangles.size(); i++)
        {
            int id0, id1, id2;
            id0 = mesh.triangles[i][0];
            id1 = mesh.triangles[i][1];
            id2 = mesh.triangles[i][2];
            vec3d p0, p1, p2;
            p0 = mesh.points[id0];
            p1 = mesh.points[id1];
            p2 = mesh.points[id2];
            short s0 = plane.Side(p0), s1 = plane.Side(p1), s2 = plane.Side(p2);
            short sum = s0 + s1 + s2;
            if (s0 == 0 && s1 == 0 && s2 == 0)
            {
                s0 = s1 = s2 = plane.CutSide(p0, p1, p2, plane);
                sum = s0 + s1 + s2;
                overlap.push_back(p0);
                overlap.push_back(p1);
                overlap.push_back(p2);
            }

            if (sum == 3 || sum == 2 || (sum == 1 && ((s0 == 1 && s1 == 0 && s2 == 0) || (s0 == 0 && s1 == 1 && s2 == 0) || (s0 == 0 && s1 == 0 && s2 == 1)))) // pos side
            {
                pos_map[id0] = true;
                pos_map[id1] = true;
                pos_map[id2] = true;
                pos.triangles.push_back(mesh.triangles[i]);
                // the plane cross the triangle edge
                if (sum == 1)
                {
                    if (s0 == 1 && s1 == 0 && s2 == 0)
                    {
                        const int edge_start = InternBorderPoint(vertex_map, id1, border, p1);
                        const int edge_end = InternBorderPoint(vertex_map, id2, border, p2);
                        if (edge_start != edge_end)
                            border_edges.emplace_back(edge_start + 1, edge_end + 1);
                    }
                    else if (s0 == 0 && s1 == 1 && s2 == 0)
                    {
                        const int edge_start = InternBorderPoint(vertex_map, id2, border, p2);
                        const int edge_end = InternBorderPoint(vertex_map, id0, border, p0);
                        if (edge_start != edge_end)
                            border_edges.emplace_back(edge_start + 1, edge_end + 1);
                    }
                    else if (s0 == 0 && s1 == 0 && s2 == 1)
                    {
                        const int edge_start = InternBorderPoint(vertex_map, id0, border, p0);
                        const int edge_end = InternBorderPoint(vertex_map, id1, border, p1);
                        if (edge_start != edge_end)
                            border_edges.emplace_back(edge_start + 1, edge_end + 1);
                    }
                }
            }
            else if (sum == -3 || sum == -2 || (sum == -1 && ((s0 == -1 && s1 == 0 && s2 == 0) || (s0 == 0 && s1 == -1 && s2 == 0) || (s0 == 0 && s1 == 0 && s2 == -1)))) // neg side
            {
                neg_map[id0] = true;
                neg_map[id1] = true;
                neg_map[id2] = true;
                neg.triangles.push_back(mesh.triangles[i]);
                // the plane cross the triangle edge
                if (sum == -1)
                {
                    if (s0 == -1 && s1 == 0 && s2 == 0)
                    {
                        const int edge_start = InternBorderPoint(vertex_map, id2, border, p2);
                        const int edge_end = InternBorderPoint(vertex_map, id1, border, p1);
                        if (edge_start != edge_end)
                            border_edges.emplace_back(edge_start + 1, edge_end + 1);
                    }
                    else if (s0 == 0 && s1 == -1 && s2 == 0)
                    {
                        const int edge_start = InternBorderPoint(vertex_map, id0, border, p0);
                        const int edge_end = InternBorderPoint(vertex_map, id2, border, p2);
                        if (edge_start != edge_end)
                            border_edges.emplace_back(edge_start + 1, edge_end + 1);
                    }
                    else if (s0 == 0 && s1 == 0 && s2 == -1)
                    {
                        const int edge_start = InternBorderPoint(vertex_map, id1, border, p1);
                        const int edge_end = InternBorderPoint(vertex_map, id0, border, p0);
                        if (edge_start != edge_end)
                            border_edges.emplace_back(edge_start + 1, edge_end + 1);
                    }
                }
            }
            else // different side
            {
                bool f0, f1, f2;
                vec3d pi0, pi1, pi2;
                f0 = plane.IntersectSegment(p0, p1, pi0);
                f1 = plane.IntersectSegment(p1, p2, pi1);
                f2 = plane.IntersectSegment(p2, p0, pi2);

                if (f0 && f1 && !f2)
                {
                    const int f0_idx = InternBorderPoint(edge_map, ClipEdgeKey(id0, id1), border, pi0);
                    const int f1_idx = InternBorderPoint(edge_map, ClipEdgeKey(id1, id2), border, pi1);
                    if (s1 == 1)
                    {
                        if (f1_idx != f0_idx)
                        {
                            border_edges.emplace_back(f1_idx + 1, f0_idx + 1); // border
                            pos_map[id1] = true;
                            neg_map[id0] = true;
                            neg_map[id2] = true;
                            pos.triangles.push_back({id1, -1 * f1_idx - 1, -1 * f0_idx - 1}); // make sure it is not zero
                            neg.triangles.push_back({id0, -1 * f0_idx - 1, -1 * f1_idx - 1});
                            neg.triangles.push_back({-1 * f1_idx - 1, id2, id0});
                        }
                        else
                        {
                            neg_map[id0] = true;
                            neg_map[id2] = true;
                            neg.triangles.push_back({-1 * f1_idx - 1, id2, id0});
                        }
                    }
                    else
                    {
                        if (f0_idx != f1_idx)
                        {
                            border_edges.emplace_back(f0_idx + 1, f1_idx + 1); // border
                            neg_map[id1] = true;
                            pos_map[id0] = true;
                            pos_map[id2] = true;
                            neg.triangles.push_back({id1, -1 * f1_idx - 1, -1 * f0_idx - 1});
                            pos.triangles.push_back({id0, -1 * f0_idx - 1, -1 * f1_idx - 1});
                            pos.triangles.push_back({-1 * f1_idx - 1, id2, id0});
                        }
                        else
                        {
                            pos_map[id0] = true;
                            pos_map[id2] = true;
                            pos.triangles.push_back({-1 * f1_idx - 1, id2, id0});
                        }
                    }
                }
                else if (f1 && f2 && !f0)
                {
                    const int f1_idx = InternBorderPoint(edge_map, ClipEdgeKey(id1, id2), border, pi1);
                    const int f2_idx = InternBorderPoint(edge_map, ClipEdgeKey(id2, id0), border, pi2);
                    if (s2 == 1)
                    {
                        if (f2_idx != f1_idx)
                        {
                            border_edges.emplace_back(f2_idx + 1, f1_idx + 1);
                            pos_map[id2] = true;
                            neg_map[id0] = true;
                            neg_map[id1] = true;
                            pos.triangles.push_back({id2, -1 * f2_idx - 1, -1 * f1_idx - 1});
                            neg.triangles.push_back({id0, -1 * f1_idx - 1, -1 * f2_idx - 1});
                            neg.triangles.push_back({-1 * f1_idx - 1, id0, id1});
                        }
                        else
                        {
                            neg_map[id0] = true;
                            neg_map[id1] = true;
                            neg.triangles.push_back({-1 * f1_idx - 1, id0, id1});
                        }
                    }
                    else
                    {
                        if (f1_idx != f2_idx)
                        {
                            border_edges.emplace_back(f1_idx + 1, f2_idx + 1);
                            neg_map[id2] = true;
                            pos_map[id0] = true;
                            pos_map[id1] = true;
                            neg.triangles.push_back({id2, -1 * f2_idx - 1, -1 * f1_idx - 1});
                            pos.triangles.push_back({id0, -1 * f1_idx - 1, -1 * f2_idx - 1});
                            pos.triangles.push_back({-1 * f1_idx - 1, id0, id1});
                        }
                        else
                        {
                            pos_map[id0] = true;
                            pos_map[id1] = true;
                            pos.triangles.push_back({-1 * f1_idx - 1, id0, id1});
                        }
                    }
                }
                else if (f2 && f0 && !f1)
                {
                    const int f2_idx = InternBorderPoint(edge_map, ClipEdgeKey(id2, id0), border, pi2);
                    const int f0_idx = InternBorderPoint(edge_map, ClipEdgeKey(id0, id1), border, pi0);
                    if (s0 == 1)
                    {
                        if (f0_idx != f2_idx)
                        {
                            border_edges.emplace_back(f0_idx + 1, f2_idx + 1);
                            pos_map[id0] = true;
                            neg_map[id1] = true;
                            neg_map[id2] = true;
                            pos.triangles.push_back({id0, -1 * f0_idx - 1, -1 * f2_idx - 1});
                            neg.triangles.push_back({id1, -1 * f2_idx - 1, -1 * f0_idx - 1});
                            neg.triangles.push_back({-1 * f2_idx - 1, id1, id2});
                        }
                        else
                        {
                            neg_map[id1] = true;
                            neg_map[id2] = true;
                            neg.triangles.push_back({-1 * f2_idx - 1, id1, id2});
                        }
                    }
                    else
                    {
                        if (f2_idx != f0_idx)
                        {
                            border_edges.emplace_back(f2_idx + 1, f0_idx + 1);
                            neg_map[id0] = true;
                            pos_map[id1] = true;
                            pos_map[id2] = true;
                            neg.triangles.push_back({id0, -1 * f0_idx - 1, -1 * f2_idx - 1});
                            pos.triangles.push_back({id1, -1 * f2_idx - 1, -1 * f0_idx - 1});
                            pos.triangles.push_back({-1 * f2_idx - 1, id1, id2});
                        }
                        else
                        {
                            pos_map[id1] = true;
                            pos_map[id2] = true;
                            pos.triangles.push_back({-1 * f2_idx - 1, id1, id2});
                        }
                    }
                }
                else if (f0 && f1 && f2)
                {
                    // The plane meets all three edges, which geometrically means it
                    // passes through one of the vertices. Decide which one: either a
                    // vertex sits on the plane, or two of the intersections coincide.
                    // When the plane misses a vertex by slightly more than those
                    // tolerances (which oblique planes do far more often than
                    // axis-aligned ones) fall back to the vertex closest to it.
                    int corner;
                    if (s0 == 0 || (s0 != 0 && s1 != 0 && s2 != 0 && SamePointDetect(pi0, pi2)))
                        corner = 0;
                    else if (s1 == 0 || (s0 != 0 && s1 != 0 && s2 != 0 && SamePointDetect(pi0, pi1)))
                        corner = 1;
                    else if (s2 == 0 || (s0 != 0 && s1 != 0 && s2 != 0 && SamePointDetect(pi1, pi2)))
                        corner = 2;
                    else
                    {
                        double d0 = fabs(p0[0] * plane.a + p0[1] * plane.b + p0[2] * plane.c + plane.d);
                        double d1 = fabs(p1[0] * plane.a + p1[1] * plane.b + p1[2] * plane.c + plane.d);
                        double d2 = fabs(p2[0] * plane.a + p2[1] * plane.b + p2[2] * plane.c + plane.d);
                        corner = (d0 <= d1 && d0 <= d2) ? 0 : ((d1 <= d2) ? 1 : 2);
                    }

                    if (corner == 0) // intersect at p0
                    {
                        // f2 = f0 = p0
                        const int f0_idx = InternBorderPoint(vertex_map, id0, border, p0);
                        edge_map[ClipEdgeKey(id0, id1)] = f0_idx;
                        edge_map[ClipEdgeKey(id2, id0)] = f0_idx;
                        const int f1_idx = InternBorderPoint(edge_map, ClipEdgeKey(id1, id2), border, pi1);
                        if (s1 == 1)
                        {
                            if (f1_idx != f0_idx)
                            {
                                border_edges.emplace_back(f1_idx + 1, f0_idx + 1);
                                pos_map[id1] = true;
                                neg_map[id2] = true;
                                pos.triangles.push_back({id1, -1 * f1_idx - 1, -1 * f0_idx - 1});
                                neg.triangles.push_back({id2, -1 * f0_idx - 1, -1 * f1_idx - 1});
                            }
                        }
                        else
                        {
                            if (f0_idx != f1_idx)
                            {
                                border_edges.emplace_back(f0_idx + 1, f1_idx + 1);
                                neg_map[id1] = true;
                                pos_map[id2] = true;
                                neg.triangles.push_back({id1, -1 * f1_idx - 1, -1 * f0_idx - 1});
                                pos.triangles.push_back({id2, -1 * f0_idx - 1, -1 * f1_idx - 1});
                            }
                        }
                    }
                    else if (corner == 1) // intersect at p1
                    {
                        // f0 = f1 = p1
                        const int f1_idx = InternBorderPoint(vertex_map, id1, border, p1);
                        edge_map[ClipEdgeKey(id0, id1)] = f1_idx;
                        edge_map[ClipEdgeKey(id1, id2)] = f1_idx;
                        const int f2_idx = InternBorderPoint(edge_map, ClipEdgeKey(id2, id0), border, pi2);
                        if (s0 == 1)
                        {
                            if (f1_idx != f2_idx)
                            {
                                border_edges.emplace_back(f1_idx + 1, f2_idx + 1);
                                pos_map[id0] = true;
                                neg_map[id2] = true;
                                pos.triangles.push_back({id0, -1 * f1_idx - 1, -1 * f2_idx - 1});
                                neg.triangles.push_back({id2, -1 * f2_idx - 1, -1 * f1_idx - 1});
                            }
                        }
                        else
                        {
                            if (f2_idx != f1_idx)
                            {
                                border_edges.emplace_back(f2_idx + 1, f1_idx + 1);
                                neg_map[id0] = true;
                                pos_map[id2] = true;
                                neg.triangles.push_back({id0, -1 * f1_idx - 1, -1 * f2_idx - 1});
                                pos.triangles.push_back({id2, -1 * f2_idx - 1, -1 * f1_idx - 1});
                            }
                        }
                    }
                    else // intersect at p2
                    {
                        // f1 = f2 = p2
                        const int f1_idx = InternBorderPoint(vertex_map, id2, border, p2);
                        edge_map[ClipEdgeKey(id1, id2)] = f1_idx;
                        edge_map[ClipEdgeKey(id2, id0)] = f1_idx;
                        const int f0_idx = InternBorderPoint(edge_map, ClipEdgeKey(id0, id1), border, pi0);
                        if (s0 == 1)
                        {
                            if (f0_idx != f1_idx)
                            {
                                border_edges.emplace_back(f0_idx + 1, f1_idx + 1);
                                pos_map[id0] = true;
                                neg_map[id1] = true;
                                pos.triangles.push_back({id0, -1 * f0_idx - 1, -1 * f1_idx - 1});
                                neg.triangles.push_back({id1, -1 * f1_idx - 1, -1 * f0_idx - 1});
                            }
                        }
                        else
                        {
                            if (f1_idx != f0_idx)
                            {
                                border_edges.emplace_back(f1_idx + 1, f0_idx + 1);
                                neg_map[id0] = true;
                                pos_map[id1] = true;
                                neg.triangles.push_back({id0, -1 * f0_idx - 1, -1 * f1_idx - 1});
                                pos.triangles.push_back({id1, -1 * f1_idx - 1, -1 * f0_idx - 1});
                            }
                        }
                    }
                }
            }
        }

        if (border.size() > 2)
        {
            int oriN = (int)border.size();
            short flag = Triangulation(border, border_edges, border_triangles, plane, arena);
            if (flag == 0)
                RemoveOutlierTriangles(border, overlap, border_edges, border_triangles, oriN, border_map, final_border, final_triangles, arena);
            else if (flag == 1)
                final_border = border; // remember to fill final_border with border!
            else
                return false; // clip failed
        }
        else
        {
            final_border = border; // remember to fill final_border with border!
        }

        // original points in two parts
        double pos_x_min = INF, pos_x_max = -INF, pos_y_min = INF, pos_y_max = -INF, pos_z_min = INF, pos_z_max = -INF;
        double neg_x_min = INF, neg_x_max = -INF, neg_y_min = INF, neg_y_max = -INF, neg_z_min = INF, neg_z_max = -INF;

        int pos_idx = 0, neg_idx = 0;
        std::pmr::vector<int> pos_proj(N, 0, &arena), neg_proj(N, 0, &arena);
        for (int i = 0; i < N; i++)
        {
            if (pos_map[i] == true)
            {
                pos.points.push_back(mesh.points[i]);
                pos_proj[i] = ++pos_idx; // 0 means not exist, so all plus 1

                pos_x_min = min(pos_x_min, mesh.points[i][0]);
                pos_x_max = max(pos_x_max, mesh.points[i][0]);
                pos_y_min = min(pos_y_min, mesh.points[i][1]);
                pos_y_max = max(pos_y_max, mesh.points[i][1]);
                pos_z_min = min(pos_z_min, mesh.points[i][2]);
                pos_z_max = max(pos_z_max, mesh.points[i][2]);
            }
            if (neg_map[i] == true)
            {
                neg.points.push_back(mesh.points[i]);
                neg_proj[i] = ++neg_idx;

                neg_x_min = min(neg_x_min, mesh.points[i][0]);
                neg_x_max = max(neg_x_max, mesh.points[i][0]);
                neg_y_min = min(neg_y_min, mesh.points[i][1]);
                neg_y_max = max(neg_y_max, mesh.points[i][1]);
                neg_z_min = min(neg_z_min, mesh.points[i][2]);
                neg_z_max = max(neg_z_max, mesh.points[i][2]);
            }
        }

        int pos_N = (int)pos.points.size(), neg_N = (int)neg.points.size();

        // border points & triangles
        for (int i = 0; i < (int)final_border.size(); i++)
        {
            pos.points.push_back(final_border[i]);
            neg.points.push_back(final_border[i]);

            pos_x_min = min(pos_x_min, final_border[i][0]);
            pos_x_max = max(pos_x_max, final_border[i][0]);
            pos_y_min = min(pos_y_min, final_border[i][1]);
            pos_y_max = max(pos_y_max, final_border[i][1]);
            pos_z_min = min(pos_z_min, final_border[i][2]);
            pos_z_max = max(pos_z_max, final_border[i][2]);

            neg_x_min = min(neg_x_min, final_border[i][0]);
            neg_x_max = max(neg_x_max, final_border[i][0]);
            neg_y_min = min(neg_y_min, final_border[i][1]);
            neg_y_max = max(neg_y_max, final_border[i][1]);
            neg_z_min = min(neg_z_min, final_border[i][2]);
            neg_z_max = max(neg_z_max, final_border[i][2]);
        }
        pos.bbox[0] = pos_x_min;
        pos.bbox[1] = pos_x_max;
        pos.bbox[2] = pos_y_min;
        pos.bbox[3] = pos_y_max;
        pos.bbox[4] = pos_z_min;
        pos.bbox[5] = pos_z_max;

        neg.bbox[0] = neg_x_min;
        neg.bbox[1] = neg_x_max;
        neg.bbox[2] = neg_y_min;
        neg.bbox[3] = neg_y_max;
        neg.bbox[4] = neg_z_min;
        neg.bbox[5] = neg_z_max;

        // triangles
        for (int i = 0; i < (int)pos.triangles.size(); i++)
        {
            int f0, f1, f2;
            if (pos.triangles[i][0] >= 0)
                f0 = pos_proj[pos.triangles[i][0]] - 1;
            else
                f0 = -1 * pos.triangles[i][0] + pos_N - 1;
            if (pos.triangles[i][1] >= 0)
                f1 = pos_proj[pos.triangles[i][1]] - 1;
            else
                f1 = -1 * pos.triangles[i][1] + pos_N - 1;
            if (pos.triangles[i][2] >= 0)
                f2 = pos_proj[pos.triangles[i][2]] - 1;
            else
                f2 = -1 * pos.triangles[i][2] + pos_N - 1;

            pos.triangles[i] = {f0, f1, f2};
        }
        for (int i = 0; i < (int)neg.triangles.size(); i++)
        {
            int f0, f1, f2;
            if (neg.triangles[i][0] >= 0)
                f0 = neg_proj[neg.triangles[i][0]] - 1;
            else
                f0 = -1 * neg.triangles[i][0] + neg_N - 1;
            if (neg.triangles[i][1] >= 0)
                f1 = neg_proj[neg.triangles[i][1]] - 1;
            else
                f1 = -1 * neg.triangles[i][1] + neg_N - 1;
            if (neg.triangles[i][2] >= 0)
                f2 = neg_proj[neg.triangles[i][2]] - 1;
            else
                f2 = -1 * neg.triangles[i][2] + neg_N - 1;

            neg.triangles[i] = {f0, f1, f2};
        }

        for (int i = 0; i < (int)final_triangles.size(); i++)
        {
            pos.triangles.push_back({pos_N + border_map[final_triangles[i][0]] - 1,
                                     pos_N + border_map[final_triangles[i][1]] - 1,
                                     pos_N + border_map[final_triangles[i][2]] - 1});
            neg.triangles.push_back({neg_N + border_map[final_triangles[i][2]] - 1,
                                     neg_N + border_map[final_triangles[i][1]] - 1,
                                     neg_N + border_map[final_triangles[i][0]] - 1});
        }

        return true;
    }
}
