#include "clip.h"
#include "clip_storage.h"
#include "clip_vertex_table.h"
#include "process.h"
#include "deps_buffers.h"
#ifdef COACD_CAPTURE_CDT_CAPS
#include "bench/probes/cdt_cap_capture.h"
#endif
#include <cstdint>

namespace coacd
{
    static bool CreatePlaneRotationMatrix(const ClipRows<vec3d> &border, vec3d &T, double R[3][3], Plane &plane)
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

    static short Triangulation(const ClipRows<vec3d> &border, const ClipRows<deps_edge> &border_edges,
                               ClipRows<vec3i> &border_triangles, Plane &plane, ClipArena &arena)
    {
        double R[3][3];
        vec3d T;

        bool flag = CreatePlaneRotationMatrix(border, T, R, plane);
        if (!flag)
            return 1;

        ClipRows<deps_xy> points;
        clip_reserve(arena, points, border.size());

        for (int i = 0; i < (int)border.size(); i++)
        {
            double x, y, z, px, py;
            x = border[i][0] - T[0];
            y = border[i][1] - T[1];
            z = border[i][2] - T[2];

            px = R[0][0] * x + R[0][1] * y + R[0][2] * z;
            py = R[1][0] * x + R[1][1] * y + R[1][2] * z;

            clip_push(arena, points, {px, py});
        }

        struct CapOutput { ClipArena &arena; ClipRows<vec3i> &rows; } output{arena, border_triangles};
        deps_output triangles{border_triangles.rows, border_triangles.count, border_triangles.capacity, &output,
            [](void *ctx, size_t count) -> void * {
                auto &out = *static_cast<CapOutput *>(ctx);
                try { clip_reserve(out.arena, out.rows, count); }
                catch (const std::bad_alloc &) { return nullptr; }
                return out.rows.rows;
            }};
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
        border_triangles.count = triangles.size;

        return 0;
    }

    static bool FaceOverlap(const ClipRows<char> &overlap_map, vec3i triangle)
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
        int first_face;
        int second_face;
        unsigned char boundary;
        bool ascending;
    };
    static constexpr CapEdge empty_cap_edge{-1, -1, 0, false};

    static void RemoveOutlierTriangles(const ClipRows<vec3d> &border, const ClipRows<vec3d> &overlap,
                                       const ClipRows<deps_edge> &border_edges, const ClipRows<vec3i> &border_triangles,
                                       int oriN, ClipRows<int> &vertex_map, ClipRows<vec3d> &final_border,
                                       ClipRows<vec3i> &final_triangles, ClipArena &arena)
    {
        // Lookup only. Keep the original directed face records and BFS order.
        ClipTable<CapEdge> edges;
        auto is_frontier = [&](const deps_edge &edge) {
            const auto entry = clip_find(edges, ClipEdgeKey(edge.first, edge.second));
            return entry && (entry->boundary == 1 || entry->boundary == 2);
        };
        ClipRows<char> overlap_map, add_vertex, remove_map;
        clip_zero_rows(arena, add_vertex, border.size());
        clip_zero_rows(arena, remove_map, border_triangles.size());

        if (!overlap.empty())
            clip_zero_rows(arena, overlap_map, border.size() + 1);
        for (int i = 0; i < (int)overlap.size(); i++)
            for (int j = 0; j < (int)border.size(); j++)
                if (SamePointDetect(overlap[i], border[j]))
                    overlap_map[j + 1] = true;

        for (const auto &[from, to] : border_edges)
            clip_claim(arena, edges, ClipEdgeKey(from, to), empty_cap_edge).boundary |= from < to ? 1 : from > to ? 2 : 3;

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
                auto &edge = clip_claim(arena, edges, ClipEdgeKey(from, to), empty_cap_edge);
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
        ClipRows<DirectedEdge> pending;
        // A face is marked before enqueue and contributes at most two edges.
        // Read seed edges in place; only generated edges need queue storage.
        if (!border_edges.empty() && border_triangles.size() <= size_t(PTRDIFF_MAX) / sizeof(DirectedEdge) / 2)
            clip_reserve(arena, pending, 2 * border_triangles.size());

        auto emit_face = [&](int face, DirectedEdge incoming, bool seed, bool flip) {
            if (face == -1 || remove_map[face]) return;
            const auto &triangle = border_triangles[face];
            if (seed && FaceOverlap(overlap_map, triangle)) return;
            remove_map[face] = true;
            clip_push(arena, final_triangles, triangle);
            for (int vertex : triangle) add_vertex[vertex - 1] = true;

            auto enqueue = [&](int from, int to) {
                if (flip) std::swap(from, to);
                if (!seed || !is_frontier({from, to})) clip_push(arena, pending, {from, to});
            };
            const auto [a, b, c] = triangle;
            if (c != incoming.from && c != incoming.to) { enqueue(b, c); enqueue(c, a); }
            else if (b != incoming.from && b != incoming.to) { enqueue(b, c); enqueue(a, b); }
            else if (a != incoming.from && a != incoming.to) { enqueue(a, b); enqueue(c, a); }
        };

        for (const auto &[from, to] : border_edges)
        {
            const auto &edge = *clip_find(edges, ClipEdgeKey(from, to)); // recorded above
            if (edge.first_face == -1) continue;
            const bool reverse = from == to || edge.ascending != (from < to);
            const int discard = reverse ? edge.second_face : edge.first_face;
            if (discard != -1) remove_map[discard] = true;
            emit_face(reverse ? edge.first_face : edge.second_face, {from, to}, true, !reverse);
        }
        for (std::size_t head = 0; head < pending.size(); ++head)
        {
            const DirectedEdge next = pending[head];
            const auto entry = clip_find(edges, ClipEdgeKey(next.from, next.to));
            if (!entry) continue;
            emit_face(entry->first_face, next, false, false);
            emit_face(entry->second_face, next, false, false);
        }

        // Border indices are dense and one-based; keep zero for removed points.
        clip_zero_rows(arena, vertex_map, border.size() + 1);
        int index = 0;
        for (int i = 0; i < (int)border.size(); i++)
        {
            if (i < oriN || add_vertex[i] == true)
            {
                clip_push(arena, final_border, border[i]);
                vertex_map[i + 1] = ++index;
            }
        }
    }

    static int InternBorderCoordinate(ClipArena &arena, ClipRows<vec3d> &border, const vec3d &point)
    {
        for (int i = 0; i < (int)border.size(); ++i)
        {
            if (fabs(border[i][0] - point[0]) < 1e-4 && fabs(border[i][1] - point[1]) < 1e-4 &&
                fabs(border[i][2] - point[2]) < 1e-4)
                return i;
        }
        const int index = (int)border.size();
        clip_push(arena, border, point);
        return index;
    }

    static int InternBorderPoint(ClipArena &arena, ClipTable<int> &indices, uint64_t key,
                                 ClipRows<vec3d> &border, const vec3d &point)
    {
        int &index = clip_claim(arena, indices, key, -1);
        if (index < 0) index = InternBorderCoordinate(arena, border, point);
        return index;
    }

    static int InternBorderPoint(ClipArena &arena, clip_vertex_table &table, int vertex,
                                 ClipRows<vec3d> &border, const vec3d &point)
    {
        assert(vertex >= 0);
        const auto key = static_cast<uint32_t>(vertex);
        auto *slot = clip_vertex_claim(&table, key);
        if (!slot)
        {
            if (table.capacity > SIZE_MAX / 2) throw std::bad_alloc{};
            const size_t n = table.capacity ? 2 * table.capacity : 4;
            auto *next = clip_take<clip_vertex_slot>(arena, n);
            std::fill_n(next, n, clip_vertex_slot{});
            if (!clip_vertex_rehash(&table, next, n)) throw std::bad_alloc{};
            slot = clip_vertex_claim(&table, key);
            if (!slot) throw std::bad_alloc{};
        }
        if (slot->border < 0) slot->border = InternBorderCoordinate(arena, border, point);
        return slot->border;
    }

    static bool clip_mesh(const Model &mesh, Model &pos, Model &neg, Plane &plane, ClipArena &arena)
    {
        ClipRows<vec3d> border, overlap, final_border;
        ClipRows<vec3i> border_triangles, final_triangles;
        ClipRows<deps_edge> border_edges;
        ClipRows<int> border_map;

        const int N = (int)mesh.points.size();
        ClipRows<unsigned char> sides;
        clip_zero_rows(arena, sides, N);
        constexpr unsigned char positive = 1, negative = 2;

        ClipTable<int> edge_map;
        clip_vertex_table vertex_map{};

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
                clip_push(arena, overlap, p0);
                clip_push(arena, overlap, p1);
                clip_push(arena, overlap, p2);
            }

            if (sum == 3 || sum == 2 || (sum == 1 && ((s0 == 1 && s1 == 0 && s2 == 0) || (s0 == 0 && s1 == 1 && s2 == 0) || (s0 == 0 && s1 == 0 && s2 == 1)))) // pos side
            {
                sides[id0] |= positive;
                sides[id1] |= positive;
                sides[id2] |= positive;
                pos.triangles.push_back(mesh.triangles[i]);
                // the plane cross the triangle edge
                if (sum == 1)
                {
                    if (s0 == 1 && s1 == 0 && s2 == 0)
                    {
                        const int edge_start = InternBorderPoint(arena, vertex_map, id1, border, p1);
                        const int edge_end = InternBorderPoint(arena, vertex_map, id2, border, p2);
                        if (edge_start != edge_end)
                            clip_push(arena, border_edges, {edge_start + 1, edge_end + 1});
                    }
                    else if (s0 == 0 && s1 == 1 && s2 == 0)
                    {
                        const int edge_start = InternBorderPoint(arena, vertex_map, id2, border, p2);
                        const int edge_end = InternBorderPoint(arena, vertex_map, id0, border, p0);
                        if (edge_start != edge_end)
                            clip_push(arena, border_edges, {edge_start + 1, edge_end + 1});
                    }
                    else if (s0 == 0 && s1 == 0 && s2 == 1)
                    {
                        const int edge_start = InternBorderPoint(arena, vertex_map, id0, border, p0);
                        const int edge_end = InternBorderPoint(arena, vertex_map, id1, border, p1);
                        if (edge_start != edge_end)
                            clip_push(arena, border_edges, {edge_start + 1, edge_end + 1});
                    }
                }
            }
            else if (sum == -3 || sum == -2 || (sum == -1 && ((s0 == -1 && s1 == 0 && s2 == 0) || (s0 == 0 && s1 == -1 && s2 == 0) || (s0 == 0 && s1 == 0 && s2 == -1)))) // neg side
            {
                sides[id0] |= negative;
                sides[id1] |= negative;
                sides[id2] |= negative;
                neg.triangles.push_back(mesh.triangles[i]);
                // the plane cross the triangle edge
                if (sum == -1)
                {
                    if (s0 == -1 && s1 == 0 && s2 == 0)
                    {
                        const int edge_start = InternBorderPoint(arena, vertex_map, id2, border, p2);
                        const int edge_end = InternBorderPoint(arena, vertex_map, id1, border, p1);
                        if (edge_start != edge_end)
                            clip_push(arena, border_edges, {edge_start + 1, edge_end + 1});
                    }
                    else if (s0 == 0 && s1 == -1 && s2 == 0)
                    {
                        const int edge_start = InternBorderPoint(arena, vertex_map, id0, border, p0);
                        const int edge_end = InternBorderPoint(arena, vertex_map, id2, border, p2);
                        if (edge_start != edge_end)
                            clip_push(arena, border_edges, {edge_start + 1, edge_end + 1});
                    }
                    else if (s0 == 0 && s1 == 0 && s2 == -1)
                    {
                        const int edge_start = InternBorderPoint(arena, vertex_map, id1, border, p1);
                        const int edge_end = InternBorderPoint(arena, vertex_map, id0, border, p0);
                        if (edge_start != edge_end)
                            clip_push(arena, border_edges, {edge_start + 1, edge_end + 1});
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
                    const int f0_idx = InternBorderPoint(arena, edge_map, ClipEdgeKey(id0, id1), border, pi0);
                    const int f1_idx = InternBorderPoint(arena, edge_map, ClipEdgeKey(id1, id2), border, pi1);
                    if (s1 == 1)
                    {
                        if (f1_idx != f0_idx)
                        {
                            clip_push(arena, border_edges, {f1_idx + 1, f0_idx + 1}); // border
                            sides[id1] |= positive;
                            sides[id0] |= negative;
                            sides[id2] |= negative;
                            pos.triangles.push_back({id1, -1 * f1_idx - 1, -1 * f0_idx - 1}); // make sure it is not zero
                            neg.triangles.push_back({id0, -1 * f0_idx - 1, -1 * f1_idx - 1});
                            neg.triangles.push_back({-1 * f1_idx - 1, id2, id0});
                        }
                        else
                        {
                            sides[id0] |= negative;
                            sides[id2] |= negative;
                            neg.triangles.push_back({-1 * f1_idx - 1, id2, id0});
                        }
                    }
                    else
                    {
                        if (f0_idx != f1_idx)
                        {
                            clip_push(arena, border_edges, {f0_idx + 1, f1_idx + 1}); // border
                            sides[id1] |= negative;
                            sides[id0] |= positive;
                            sides[id2] |= positive;
                            neg.triangles.push_back({id1, -1 * f1_idx - 1, -1 * f0_idx - 1});
                            pos.triangles.push_back({id0, -1 * f0_idx - 1, -1 * f1_idx - 1});
                            pos.triangles.push_back({-1 * f1_idx - 1, id2, id0});
                        }
                        else
                        {
                            sides[id0] |= positive;
                            sides[id2] |= positive;
                            pos.triangles.push_back({-1 * f1_idx - 1, id2, id0});
                        }
                    }
                }
                else if (f1 && f2 && !f0)
                {
                    const int f1_idx = InternBorderPoint(arena, edge_map, ClipEdgeKey(id1, id2), border, pi1);
                    const int f2_idx = InternBorderPoint(arena, edge_map, ClipEdgeKey(id2, id0), border, pi2);
                    if (s2 == 1)
                    {
                        if (f2_idx != f1_idx)
                        {
                            clip_push(arena, border_edges, {f2_idx + 1, f1_idx + 1});
                            sides[id2] |= positive;
                            sides[id0] |= negative;
                            sides[id1] |= negative;
                            pos.triangles.push_back({id2, -1 * f2_idx - 1, -1 * f1_idx - 1});
                            neg.triangles.push_back({id0, -1 * f1_idx - 1, -1 * f2_idx - 1});
                            neg.triangles.push_back({-1 * f1_idx - 1, id0, id1});
                        }
                        else
                        {
                            sides[id0] |= negative;
                            sides[id1] |= negative;
                            neg.triangles.push_back({-1 * f1_idx - 1, id0, id1});
                        }
                    }
                    else
                    {
                        if (f1_idx != f2_idx)
                        {
                            clip_push(arena, border_edges, {f1_idx + 1, f2_idx + 1});
                            sides[id2] |= negative;
                            sides[id0] |= positive;
                            sides[id1] |= positive;
                            neg.triangles.push_back({id2, -1 * f2_idx - 1, -1 * f1_idx - 1});
                            pos.triangles.push_back({id0, -1 * f1_idx - 1, -1 * f2_idx - 1});
                            pos.triangles.push_back({-1 * f1_idx - 1, id0, id1});
                        }
                        else
                        {
                            sides[id0] |= positive;
                            sides[id1] |= positive;
                            pos.triangles.push_back({-1 * f1_idx - 1, id0, id1});
                        }
                    }
                }
                else if (f2 && f0 && !f1)
                {
                    const int f2_idx = InternBorderPoint(arena, edge_map, ClipEdgeKey(id2, id0), border, pi2);
                    const int f0_idx = InternBorderPoint(arena, edge_map, ClipEdgeKey(id0, id1), border, pi0);
                    if (s0 == 1)
                    {
                        if (f0_idx != f2_idx)
                        {
                            clip_push(arena, border_edges, {f0_idx + 1, f2_idx + 1});
                            sides[id0] |= positive;
                            sides[id1] |= negative;
                            sides[id2] |= negative;
                            pos.triangles.push_back({id0, -1 * f0_idx - 1, -1 * f2_idx - 1});
                            neg.triangles.push_back({id1, -1 * f2_idx - 1, -1 * f0_idx - 1});
                            neg.triangles.push_back({-1 * f2_idx - 1, id1, id2});
                        }
                        else
                        {
                            sides[id1] |= negative;
                            sides[id2] |= negative;
                            neg.triangles.push_back({-1 * f2_idx - 1, id1, id2});
                        }
                    }
                    else
                    {
                        if (f2_idx != f0_idx)
                        {
                            clip_push(arena, border_edges, {f2_idx + 1, f0_idx + 1});
                            sides[id0] |= negative;
                            sides[id1] |= positive;
                            sides[id2] |= positive;
                            neg.triangles.push_back({id0, -1 * f0_idx - 1, -1 * f2_idx - 1});
                            pos.triangles.push_back({id1, -1 * f2_idx - 1, -1 * f0_idx - 1});
                            pos.triangles.push_back({-1 * f2_idx - 1, id1, id2});
                        }
                        else
                        {
                            sides[id1] |= positive;
                            sides[id2] |= positive;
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
                        const int f0_idx = InternBorderPoint(arena, vertex_map, id0, border, p0);
                        clip_claim(arena, edge_map, ClipEdgeKey(id0, id1), -1) = f0_idx;
                        clip_claim(arena, edge_map, ClipEdgeKey(id2, id0), -1) = f0_idx;
                        const int f1_idx = InternBorderPoint(arena, edge_map, ClipEdgeKey(id1, id2), border, pi1);
                        if (s1 == 1)
                        {
                            if (f1_idx != f0_idx)
                            {
                                clip_push(arena, border_edges, {f1_idx + 1, f0_idx + 1});
                                sides[id1] |= positive;
                                sides[id2] |= negative;
                                pos.triangles.push_back({id1, -1 * f1_idx - 1, -1 * f0_idx - 1});
                                neg.triangles.push_back({id2, -1 * f0_idx - 1, -1 * f1_idx - 1});
                            }
                        }
                        else
                        {
                            if (f0_idx != f1_idx)
                            {
                                clip_push(arena, border_edges, {f0_idx + 1, f1_idx + 1});
                                sides[id1] |= negative;
                                sides[id2] |= positive;
                                neg.triangles.push_back({id1, -1 * f1_idx - 1, -1 * f0_idx - 1});
                                pos.triangles.push_back({id2, -1 * f0_idx - 1, -1 * f1_idx - 1});
                            }
                        }
                    }
                    else if (corner == 1) // intersect at p1
                    {
                        // f0 = f1 = p1
                        const int f1_idx = InternBorderPoint(arena, vertex_map, id1, border, p1);
                        clip_claim(arena, edge_map, ClipEdgeKey(id0, id1), -1) = f1_idx;
                        clip_claim(arena, edge_map, ClipEdgeKey(id1, id2), -1) = f1_idx;
                        const int f2_idx = InternBorderPoint(arena, edge_map, ClipEdgeKey(id2, id0), border, pi2);
                        if (s0 == 1)
                        {
                            if (f1_idx != f2_idx)
                            {
                                clip_push(arena, border_edges, {f1_idx + 1, f2_idx + 1});
                                sides[id0] |= positive;
                                sides[id2] |= negative;
                                pos.triangles.push_back({id0, -1 * f1_idx - 1, -1 * f2_idx - 1});
                                neg.triangles.push_back({id2, -1 * f2_idx - 1, -1 * f1_idx - 1});
                            }
                        }
                        else
                        {
                            if (f2_idx != f1_idx)
                            {
                                clip_push(arena, border_edges, {f2_idx + 1, f1_idx + 1});
                                sides[id0] |= negative;
                                sides[id2] |= positive;
                                neg.triangles.push_back({id0, -1 * f1_idx - 1, -1 * f2_idx - 1});
                                pos.triangles.push_back({id2, -1 * f2_idx - 1, -1 * f1_idx - 1});
                            }
                        }
                    }
                    else // intersect at p2
                    {
                        // f1 = f2 = p2
                        const int f1_idx = InternBorderPoint(arena, vertex_map, id2, border, p2);
                        clip_claim(arena, edge_map, ClipEdgeKey(id1, id2), -1) = f1_idx;
                        clip_claim(arena, edge_map, ClipEdgeKey(id2, id0), -1) = f1_idx;
                        const int f0_idx = InternBorderPoint(arena, edge_map, ClipEdgeKey(id0, id1), border, pi0);
                        if (s0 == 1)
                        {
                            if (f0_idx != f1_idx)
                            {
                                clip_push(arena, border_edges, {f0_idx + 1, f1_idx + 1});
                                sides[id0] |= positive;
                                sides[id1] |= negative;
                                pos.triangles.push_back({id0, -1 * f0_idx - 1, -1 * f1_idx - 1});
                                neg.triangles.push_back({id1, -1 * f1_idx - 1, -1 * f0_idx - 1});
                            }
                        }
                        else
                        {
                            if (f1_idx != f0_idx)
                            {
                                clip_push(arena, border_edges, {f1_idx + 1, f0_idx + 1});
                                sides[id0] |= negative;
                                sides[id1] |= positive;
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
        ClipRows<int> pos_proj, neg_proj;
        clip_zero_rows(arena, pos_proj, N);
        clip_zero_rows(arena, neg_proj, N);
        for (int i = 0; i < N; i++)
        {
            if (sides[i] & positive)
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
            if (sides[i] & negative)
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
    bool Clip(const Model &mesh, Model &pos, Model &neg, Plane &plane, ClipScratch &scratch)
    {
        if (!scratch.buffer)
            scratch.buffer = std::make_unique_for_overwrite<std::byte[]>(ClipScratch::Capacity);
        ClipSpill *overflow = nullptr;
        ClipArena arena{{reinterpret_cast<unsigned char *>(scratch.buffer.get()), ClipScratch::Capacity, 0, 0},
                        &overflow, allocate_clip_spill};
        try
        {
            const bool result = clip_mesh(mesh, pos, neg, plane, arena);
            release_clip_spills(overflow);
            return result;
        }
        catch (...)
        {
            release_clip_spills(overflow);
            throw;
        }
    }

}
