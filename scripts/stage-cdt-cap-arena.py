#!/usr/bin/env python3
"""Stage the remaining C++ constraint driver for the benchmark cap."""
import argparse
from pathlib import Path
import subprocess

ROOT = Path(__file__).resolve().parents[1]
CDT = ROOT / '3rd/cdt'
PIN = 'ec03b309fd18102ab1da069f2edf3b37be5d1fb3'


def cap_header(notice):
    return notice + '''#ifndef COACD_STAGED_CAP_TRIANGULATION_H
#define COACD_STAGED_CAP_TRIANGULATION_H

#include "cdt_cap_insert.h"
#include "cdt_cavity_discovery.h"
#include "cdt_cavity_fill.h"
#include <algorithm>

namespace CDT {

constexpr unsigned noNeighbor = UINT_MAX;
constexpr unsigned noVertex = UINT_MAX;

template<typename T>
class Triangulation {
public:
    cdt_cap_mesh mesh{};
    cdt_edge_table fixedEdges{nullptr, nullptr, 0, 0, 1};

    void setCapScratch(cdt_flip_stack& flip, cdt_cap_scratch& arena)
    {
        m_flipScratch = &flip;
        m_arena = &arena;
        fixedEdges.arena = m_cavity.outer.arena = m_cavity.arena = &arena;
    }
    deps_status capStatus() const { return m_capStatus; }

    void insertVertices(const deps_xy* points, size_t count, cdt_bulk_box box)
    {
        if(mesh.points.count) { m_capStatus = DEPS_ERROR; return; }
        if(!cdt_cap_reserve_topology(m_arena, &mesh.triangles, &mesh.points, &mesh.adjacent, cdt_cap_seed_size(count)))
        { m_capStatus = DEPS_OUT_OF_MEMORY; return; }

        cdt_cap_seed_rows(cdt_cap_mesh_topology(&mesh), static_cast<deps_xy*>(mesh.points.items), points, count, box);
        mesh.triangles.count = 1;
        mesh.adjacent.count = mesh.points.count = count + CDT_SUPER_VERTICES;
        m_capStatus = cdt_cap_insert_bulk(m_arena, &mesh, m_flipScratch, box);
        if(m_capStatus != DEPS_OK) return;
        assert(mesh.points.count == count + CDT_SUPER_VERTICES);
        assert(mesh.triangles.count == 2 * count + 1);
    }

    template<class It, class A, class B>
    void insertEdges(It first, It last, A getStart, B getEnd)
    {
        cdt_cavity_tasks tasks{m_arena, nullptr, 0, 0};
        cdt_arena_rows remaining{};
        for(; first != last; ++first)
        {
            const cdt_edge_pair edge = cdt_edge_pair_make(getStart(*first) + CDT_SUPER_VERTICES,
                                                         getEnd(*first) + CDT_SUPER_VERTICES);
            insertEdge(edge, remaining, tasks);
            if(m_capStatus != DEPS_OK) return;
        }
    }

private:
    void insertEdge(cdt_edge_pair edge, cdt_arena_rows& remaining, cdt_cavity_tasks& tasks);
    void insertEdgeIteration(cdt_edge_pair edge, cdt_arena_rows& remaining, cdt_cavity_tasks& tasks);

    deps_status m_capStatus = DEPS_OK;
    cdt_flip_stack* m_flipScratch = nullptr;
    cdt_cap_scratch* m_arena = nullptr;
    static_assert(sizeof(deps_xy) == sizeof(cdt_point2));
    static_assert(offsetof(deps_xy, x) == offsetof(cdt_point2, x));
    static_assert(offsetof(deps_xy, y) == offsetof(cdt_point2, y));
    cdt_cavity_path m_cavity{nullptr, {}, {}, {}, {nullptr, nullptr, 0, 0, 1}};
};

template <typename T>
void Triangulation<T>::insertEdge(cdt_edge_pair edge, cdt_arena_rows& remaining, cdt_cavity_tasks& tasks)
{
    remaining.count = 0;
    if(!cdt_cap_push_edge(m_arena, &remaining, edge)) { m_capStatus = DEPS_OUT_OF_MEMORY; return; }
    while(remaining.count)
    {
        insertEdgeIteration(cdt_cap_pop_edge(&remaining), remaining, tasks);
        if(m_capStatus != DEPS_OK) return;
    }
}

template <typename T>
void Triangulation<T>::insertEdgeIteration(
    const cdt_edge_pair edge, cdt_arena_rows& remaining, cdt_cavity_tasks& tasks)
{
    const unsigned start = edge.v1, end = edge.v2;
    if(start == end) return;
    const auto topology = cdt_cap_mesh_topology(&mesh);
    if(cdt_fan_has_edge(topology.triangles, topology.adjacent[start], start, end))
    {
        m_capStatus = cdt_cap_fix_edge(&fixedEdges, edge);
        return;
    }

    const auto* points = static_cast<const unsigned char*>(mesh.points.items);
    const cdt_point2 a = cdt_point_read(points, start), b = cdt_point_read(points, end);
    const double tolerance = cdt_segment_tolerance(a, b);
    const auto hit = cdt_fan_intersect(topology.triangles, points, topology.adjacent[start], start, a, b, tolerance);
    if(hit.left == noVertex) { m_capStatus = DEPS_NO_RESULT; return; }
    if(hit.triangle == noNeighbor)
    {
        m_capStatus = cdt_cap_fix_edge(&fixedEdges, cdt_edge_pair_make(start, hit.left));
        if(m_capStatus == DEPS_OK && !cdt_cap_push_edge(m_arena, &remaining, cdt_edge_pair_make(hit.left, end)))
            m_capStatus = DEPS_OUT_OF_MEMORY;
        return;
    }

    cdt_cavity_exit pathEnd;
    m_capStatus = cdt_cavity_discover(&m_cavity, topology.triangles, points, &fixedEdges, edge, hit,
                                     a, b, tolerance, &pathEnd);
    if(m_capStatus != DEPS_OK) return;
    if(pathEnd.after != noNeighbor)
    {
        unsigned split;
        m_capStatus = cdt_cap_split_fixed(m_arena, &mesh, m_flipScratch, &fixedEdges, pathEnd.edge,
                                         {pathEnd.point.x, pathEnd.point.y}, pathEnd.before, pathEnd.after, &split);
        if(m_capStatus == DEPS_OK && (!cdt_cap_push_edge(m_arena, &remaining, cdt_edge_pair_make(start, split)) ||
                                     !cdt_cap_push_edge(m_arena, &remaining, cdt_edge_pair_make(split, end))))
            m_capStatus = DEPS_OUT_OF_MEMORY;
        return;
    }

    auto& reuse = m_cavity.triangles;
    assert(reuse.count >= 2);
    if(topology.adjacent[start] == reuse.items[0]) cdt_fan_pivot(topology, start);
    if(topology.adjacent[pathEnd.end] == reuse.items[reuse.count - 1]) cdt_fan_pivot(topology, pathEnd.end);
    const auto& left = m_cavity.left;
    const auto& right = m_cavity.right;
    std::reverse(right.items, right.items + right.count);
    const unsigned rootLeft = reuse.items[--reuse.count];
    const unsigned rootRight = reuse.items[--reuse.count];
    m_capStatus = cdt_cavity_fill(topology, points, left.items, static_cast<unsigned>(left.count),
                                 rootLeft, rootRight, &m_cavity.outer, reuse.items, &reuse.count, &tasks);
    if(m_capStatus != DEPS_OK) return;
    m_capStatus = cdt_cavity_fill(topology, points, right.items, static_cast<unsigned>(right.count),
                                 rootRight, rootLeft, &m_cavity.outer, reuse.items, &reuse.count, &tasks);
    if(m_capStatus != DEPS_OK) return;
    assert(reuse.count == 0);

    m_capStatus = cdt_cap_fix_edge(&fixedEdges, cdt_edge_pair_make(start, pathEnd.end));
    if(m_capStatus == DEPS_OK && pathEnd.end != end &&
       !cdt_cap_push_edge(m_arena, &remaining, cdt_edge_pair_make(pathEnd.end, end)))
        m_capStatus = DEPS_OUT_OF_MEMORY;
}

} // namespace CDT
#endif
'''


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument('output', type=Path, help='new overlay directory below build/')
    out = parser.parse_args().output.resolve()
    if not out.is_relative_to(ROOT / 'build') or out == ROOT / 'build' or out.exists():
        parser.error('output must be a new directory below build/')
    try:
        commit = subprocess.check_output(['git', '-C', str(CDT), 'rev-parse', 'HEAD'], encoding='utf-8').strip()
        dirty = subprocess.check_output(['git', '-C', str(CDT), 'status', '--porcelain', '--', 'CDT/include'],
                                        encoding='utf-8')
        if commit != PIN or dirty:
            raise ValueError('expected clean CDT headers at ' + PIN)
        pinned = (CDT / 'CDT/include/Triangulation.h').read_text(encoding='utf-8')
        notice = pinned.split('#ifndef', 1)[0]
        out.mkdir(parents=True)
        (out / 'Triangulation.h').write_text(cap_header(notice), encoding='utf-8', newline='\n')
    except (OSError, ValueError, subprocess.CalledProcessError) as error:
        parser.exit(1, f'CDT overlay: {error}\n')


if __name__ == '__main__':
    main()
