#!/usr/bin/env python3
"""Stage the pinned CDT cap arena overlay for the replay probe."""
import argparse
from collections import Counter
from pathlib import Path
import re
import subprocess

ROOT = Path(__file__).resolve().parents[1]
CDT = ROOT / '3rd/cdt'
PIN = 'ec03b309fd18102ab1da069f2edf3b37be5d1fb3'


def replace(text, old, new, count=1):
    if text.count(old) != count:
        raise ValueError(f'overlay does not match pinned source: {old.splitlines()[0]}')
    return text.replace(old, new)


def implementation(text):
    # Constraint discovery and its C++ handoff replace the pinned method.
    start_method = 'template <typename T, typename TNearPointLocator>\nvoid Triangulation<T, TNearPointLocator>::'
    text = cut(text, start_method + 'insertEdgeIteration(', start_method + 'insertEdge(')
    # Cap output scans ordered rows and does not finalize or iterate the
    # fixed-edge set. Do not port the unrelated topology-finalization path.
    start = text.index('    m_vertTris = TriIndVec();')
    end = text.index('\n}\n\ntemplate <typename T, typename TNearPointLocator>\n'
                     'void Triangulation<T, TNearPointLocator>::initializedWithCustomSuperGeometry()', start)
    text = text[:start] + '    throw std::logic_error("cap arena does not finalize triangulations");' + text[end:]
    text = replace(text, 'fixedEdges.count(', 'fixedEdges.contains(', 6)
    text = replace(text, 'fixedEdges.insert(edge).second', 'fixedEdges.insert(edge)')
    text = replace(text, '            if(!fixedEdges.empty() &&\n'
                         '               fixedEdges.find(flippedEdge) != fixedEdges.end())',
                   '            if(fixedEdges.contains(flippedEdge))')
    text = replace(text, '    std::stack<TriInd> triStack = insertVertexOnEdge(iSplitVert, iT, iTopo);',
                   '    cdt_flip_stack& triStack = *m_flipScratch;\n'
                   '    triStack.size = 0;\n'
                   '    insertVertexOnEdge(iSplitVert, iT, iTopo, triStack);')
    for vertex, expression in [
        ('iV1', '        trisAt[1] == noNeighbor ? insertVertexInsideTriangle(iV1, trisAt[0])\n'
                 '                                : insertVertexOnEdge(iV1, trisAt[0], trisAt[1]);'),
        ('iVert', '        trisAt[1] == noNeighbor\n'
                  '            ? insertVertexInsideTriangle(iVert, trisAt[0])\n'
                  '            : insertVertexOnEdge(iVert, trisAt[0], trisAt[1]);'),
    ]:
        text = replace(text, '    std::stack<TriInd> triStack =\n' + expression,
                       '    cdt_flip_stack& triStack = *m_flipScratch;\n'
                       '    triStack.size = 0;\n'
                       '    if(trisAt[1] == noNeighbor)\n'
                       f'        insertVertexInsideTriangle({vertex}, trisAt[0], triStack);\n'
                       '    else\n'
                       f'        insertVertexOnEdge({vertex}, trisAt[0], trisAt[1], triStack);')
    text = replace(text, 'std::stack<TriInd>& triStack', 'cdt_flip_stack& triStack')
    text = replace(text, 'while(!triStack.empty())', 'while(triStack.size)', 2)
    text = replace(text, '        const TriInd iT = triStack.top();\n        triStack.pop();',
                   '        const TriInd iT = cdt_flip_pop(&triStack);', 2)
    for index in ('iT', 'iTopo'):
        text = replace(text, f'            triStack.push({index});',
                       f'            if(!cdt_flip_push(&triStack, {index})) throw std::bad_alloc();', 2)
    for name, args, order in [
        ('InsideTriangle', '    VertInd v,\n    TriInd iT', ('iT', 'iNewT1', 'iNewT2')),
        ('OnEdge', '    VertInd v,\n    TriInd iT1,\n    TriInd iT2', ('iT1', 'iTnew2', 'iT2', 'iTnew1')),
    ]:
        method = f'Triangulation<T, TNearPointLocator>::insertVertex{name}'
        gap = '\n' if name == 'InsideTriangle' else ' '
        text = replace(text, f'std::stack<TriInd>{gap}{method}(\n{args})',
                       f'void {method}(\n{args},\n    cdt_flip_stack& newTriangles)')
        old = '    std::stack<TriInd> newTriangles;\n' + ''.join(f'    newTriangles.push({i});\n' for i in order)
        new = '\n'.join(f'    if(!cdt_flip_push(&newTriangles, {i})) throw std::bad_alloc();' for i in order)
        text = replace(text, old + '    return newTriangles;', new)
    return bulk_order(storage_status(decline_status(cap_only_metadata(text))))


def check_call(text, code, failure='return;'):
    pattern = re.compile(r'^([ ]+)' + re.escape(code) + r'$', re.M)
    text, found = pattern.subn(lambda m: f'{m[0]}\n{m[1]}if(m_capStatus != DEPS_OK) {failure}', text)
    if found != 1:
        raise ValueError(f'overlay call count mismatch: {code}')
    return text


def storage_status(text):
    # The arena state is discarded on any failure. Stop at the failing
    # operation and propagate through each caller before reading partial rows.
    start = text.index('\n{\n', text.index('::insertVertex_FlipFixedEdges('))
    end = text.index('\n}\n', start)
    text = text[:start] + '\n{\n    std::abort(); // Only used by unsupported conform-to-edge mode.' + text[end:]
    for message in ('cap arena does not finalize triangulations', 'unsupported in cap arena'):
        text = replace(text, f'throw std::logic_error("{message}");', 'std::abort();', 2 if message == 'unsupported in cap arena' else 1)
    text = replace(text, '    throw Error("No triangle was found at position", CDT_SOURCE_LOCATION);', '    return out;')
    text = replace(text, 'throw std::bad_alloc();', '{ m_capStatus = DEPS_OUT_OF_MEMORY; return; }', 9)
    text = check_call(text, 'fixEdge(half1);')
    for code in ('insertVertexOnEdge(iSplitVert, iT, iTopo, triStack);',
                 'tryAddVertexToLocator(iSplitVert);', 'ensureDelaunayByEdgeFlips(iSplitVert, triStack);',
                 'const VertInd iSplitVert = addSplitEdgeVertex(splitVert, iT, iTopo);'):
        text = check_call(text, code, 'return noVertex;')
    text = replace(text, '    return iSplitVert;\n}\n\ntemplate <typename T, typename TNearPointLocator>\nvoid Triangulation<T, TNearPointLocator>::fixEdge(',
                   '    return m_capStatus == DEPS_OK ? iSplitVert : noVertex;\n}\n\n'
                   'template <typename T, typename TNearPointLocator>\nvoid Triangulation<T, TNearPointLocator>::fixEdge(')
    text = replace(text, '    ensureDelaunayByEdgeFlips(iVert, triStack);',
                   '    if(m_capStatus == DEPS_OK) ensureDelaunayByEdgeFlips(iVert, triStack);')
    text = replace(text, '    const VertInd walkStart = m_nearPtLocator.nearPoint(v, vertices);',
                   '    const VertInd walkStart = m_nearPtLocator.nearPoint(v, vertices);\n'
                   '    if(walkStart == noVertex) { m_capStatus = DEPS_OUT_OF_MEMORY; return; }')
    text = replace(text, '        m_nearPtLocator.initialize(vertices);',
                   '        if(!m_nearPtLocator.initialize(vertices)) m_capStatus = DEPS_OUT_OF_MEMORY;', 2)
    text = replace(text, '        m_nearPtLocator.addPoint(v, vertices);',
                   '        if(!m_nearPtLocator.addPoint(v, vertices)) m_capStatus = DEPS_OUT_OF_MEMORY;')
    text = replace(text, '\n    m_nearPtLocator.initialize(vertices);',
                   '\n    if(!m_nearPtLocator.initialize(vertices)) m_capStatus = DEPS_OUT_OF_MEMORY;')
    text = replace(text, '    fixedEdges.insert(edge);',
                   '    uint32_t* slot;\n'
                   '    if(cdt_edge_insert(&fixedEdges, cdt_edge_pair_key(edge), 0, &slot) < 0)\n'
                   '        m_capStatus = DEPS_OUT_OF_MEMORY;')
    return text


def decline_status(text):
    # These sentinels are outside the valid vertex/triangle ID range. An
    # on-constraint vertex already returns noNeighbor for the triangle alone.
    text = replace(text, '    throw Error(\n'
                         '        "Could not find vertex triangle intersected by an edge.",\n'
                         '        CDT_SOURCE_LOCATION);',
                   '    return make_tuple(noNeighbor, noVertex, noVertex);')
    start = text.index('    if(loc == PtTriLocation::Outside)\n        throw Error')
    end = text.index('\n    out[0] = iT;', start)
    text = text[:start] + ('    if(loc == PtTriLocation::Outside || loc == PtTriLocation::OnVertex)\n'
                           '        return out;\n') + text[end:]
    for call in ('insertVertex(iV);', 'insertVertex(*it);', 'insertVertex(iVert, walkStart);'):
        text = replace(text, f'{call}\n', f'{call}\n        if(m_capStatus != DEPS_OK) return;\n')
    text = replace(text, '    insertVertex(iVert, walkStart);\n        if(m_capStatus != DEPS_OK) return;',
                   '    insertVertex(iVert, walkStart);\n    if(m_capStatus != DEPS_OK) return;')
    return replace(text, '    const array<TriInd, 2> trisAt = walkingSearchTrianglesAt(iVert, walkStart);',
                   '    const array<TriInd, 2> trisAt = walkingSearchTrianglesAt(iVert, walkStart);\n'
                   '    if(trisAt[0] == noNeighbor) { m_capStatus = DEPS_NO_RESULT; return; }')


def cap_only_metadata(text):
    # The cap only uses TryResolve and scans raw triangles. Overlap counts
    # feed layer classification; originals feed conformance and NotAllowed
    # diagnostics. Neither gets read for cap geometry, including edge splits.
    text = replace(text, '    if(!fixedEdges.insert(edge))\n    {\n'
                         '        ++overlapCount[edge]; // if edge is already fixed increment the counter\n    }',
                   '    fixedEdges.insert(edge);')
    start = text.index('    // maintain overlaps\n')
    end = text.index('\n}', start)
    text = text[:start].rstrip('\n') + text[end:]
    text = replace(text, '    const Edge& originalEdge)\n{\n    fixEdge(edge);\n'
                         '    if(edge != originalEdge)\n'
                         '        detail::insert_unique(pieceToOriginals[edge], originalEdge);',
                   '    const Edge&)\n{\n    fixEdge(edge);')
    for name in ('conformToEdgeIteration', 'peelLayer'):
        start = text.index('\n{\n', text.index(f'::{name}('))
        end = text.index('\n}\n', start)
        text = text[:start] + '\n{\n    throw std::logic_error("unsupported in cap arena");' + text[end:]
    if 'overlapCount' in text or 'pieceToOriginals' in text:
        raise ValueError('unexpected cap metadata use')
    return text


def bulk_order(text):
    text = replace(text, '#include "portable_nth_element.hpp"',
                   '#include "cdt_bulk_order.h"\n#include <memory>\n#include <type_traits>')
    start = text.index('namespace detail\n{\n\n// log2 implementation')
    end = text.index('template <typename T, typename TNearPointLocator>\n'
                     'void Triangulation<T, TNearPointLocator>::insertVertices_KDTreeBFS(', start)
    text = text[:start] + text[end:]
    text = replace(text, '    Box2d<T> box)', '    cdt_bulk_box box)')
    start = text.index('\n{\n', text.index('::insertVertices_KDTreeBFS('))
    end = text.index('\n}\n', start)
    return text[:start] + '''
{
    const unsigned count = static_cast<unsigned>(vertices.count) - superGeomVertCount;
    if (!count) return;
    auto& arena = *m_arena;
    const size_t mark = arena.used;
    const unsigned capacity = cdt_bulk_capacity(count);
    auto* ids = static_cast<unsigned*>(cdt_cap_take(&arena, count, sizeof(unsigned), alignof(unsigned)));
    auto* tasks = static_cast<cdt_bulk_task*>(cdt_cap_take(&arena, capacity, sizeof(cdt_bulk_task), alignof(cdt_bulk_task)));
    if (!ids || !tasks) { m_capStatus = DEPS_OUT_OF_MEMORY; return; }
    // Start lifetimes of trivial rows without initializing unused slots.
    std::uninitialized_default_construct_n(ids, count);
    std::uninitialized_default_construct_n(tasks, capacity);
    const size_t reservedEnd = arena.used;
    const auto* points = static_cast<const unsigned char*>(vertices.items);
    const cdt_axis_view axes[2] = {{points, sizeof(deps_xy), offsetof(deps_xy, x)},
                                  {points, sizeof(deps_xy), offsetof(deps_xy, y)}};
    cdt_bulk_order order;
    if (!cdt_bulk_begin(&order, ids, count, tasks, capacity, superGeomVertCount, count, box, axes))
    { m_capStatus = DEPS_ERROR; return; }
    unsigned vertex, parent;
    int next;
    while ((next = cdt_bulk_next(&order, &vertex, &parent)) > 0)
    {
        insertVertex(vertex, parent);
        if (m_capStatus != DEPS_OK) return;
    }
    if (next < 0) { m_capStatus = DEPS_ERROR; return; }
    // Reclaim the scheduler only if no live storage followed its slices.
    if (arena.used == reservedEnd) arena.used = mark;''' + text[end:]


CLASS_TEMPLATE = 'template <typename T, typename TNearPointLocator>'
CLASS_NAME = 'Triangulation<T, TNearPointLocator>'


def method_blocks(text):
    # Pinned definitions open and close on unindented brace lines. Keep an
    # explicit allowlist, so dormant templates never reach the compiler.
    pattern = r'^' + re.escape(CLASS_TEMPLATE) + r'\n([^{}]+?)\n\{\n.*?^\}\n'
    for match in re.finditer(pattern, text, re.M | re.S):
        names = re.findall(re.escape(CLASS_NAME) + r'::(\w+)\(', match[1])
        if len(names) == 1:
            yield names[0], match[0]


def one_type(text):
    return text.replace(CLASS_TEMPLATE, 'template <typename T>').replace(CLASS_NAME, 'Triangulation<T>')


def cap_header(text):
    edges, = (block for name, block in method_blocks(text) if name == 'insertEdges')
    start = edges.index('    if(isFinalized())')
    end = edges.index('    for(; first != last; ++first)', start)
    edges = edges[:start] + '''    cdt_cavity_tasks tppIterations{m_arena, nullptr, 0, 0};
    cdt_arena_rows remaining{};
''' + edges[end:]
    edges = replace(edges, ' + m_nTargetVerts)', ' + nSuperTriangleVertices)', 2)
    edges = replace(edges, '        insertEdge(edge, edge, remaining, tppIterations);',
                    '        insertEdge(edge, remaining, tppIterations);\n'
                    '        if(m_capStatus != DEPS_OK) return;')
    edges = replace(edges, '        const Edge edge(', '        const cdt_edge_pair edge = cdt_edge_pair_make(')
    notice = text.split('#ifndef', 1)[0]
    return notice + '''#ifndef COACD_STAGED_CAP_TRIANGULATION_H
#define COACD_STAGED_CAP_TRIANGULATION_H

#include "cdt_cap_rows.h"
#include "cdt_cavity_discovery.h"
#include "cdt_cavity_fill.h"
#include <array>

namespace CDT {

using TriInd = unsigned;
using VertInd = unsigned;
constexpr TriInd noNeighbor = UINT_MAX;
constexpr VertInd noVertex = UINT_MAX;
constexpr VertInd nSuperTriangleVertices = CDT_SUPER_VERTICES;

template<typename T>
class Triangulation {
public:
    cdt_arena_rows triangles{};
    cdt_edge_table fixedEdges{nullptr, nullptr, 0, 0, 1};

    void setCapScratch(cdt_flip_stack& flip, cdt_cap_scratch& arena)
    {
        m_flipScratch = &flip;
        m_arena = &arena;
        fixedEdges.arena = m_cavity.outer.arena = m_cavity.arena = &arena;
    }
    deps_status capStatus() const { return m_capStatus; }

    void insertVertices(const deps_xy* points, size_t count, cdt_bulk_box box);
    template<class It, class A, class B> void insertEdges(It first, It last, A getStart, B getEnd);

private:
    void insertVerticesBulk(VertInd superGeomVertCount, cdt_bulk_box box);
    void insertVertex(VertInd iVert, VertInd walkStart);
    void insertVertexInsideTriangle(VertInd v, TriInd iT, cdt_flip_stack& newTriangles);
    void insertVertexOnEdge(VertInd v, TriInd iT1, TriInd iT2, cdt_flip_stack& newTriangles);
    std::array<TriInd, 2> walkingSearchTrianglesAt(VertInd iV, VertInd startVertex) const;
    template<bool KeepConstraints> void ensureDelaunayByEdgeFlips(VertInd iV1, cdt_flip_stack& triStack);
    cdt_topology_view topologyView()
    {
        return {static_cast<unsigned char*>(triangles.items), static_cast<unsigned*>(m_vertTris.items)};
    }

    void insertEdge(cdt_edge_pair edge, cdt_arena_rows& remaining, cdt_cavity_tasks& tppIterations);
    void insertEdgeIteration(cdt_edge_pair edge, cdt_arena_rows& remaining, cdt_cavity_tasks& tppIterations);
    void fixEdge(cdt_edge_pair edge);
    void splitFixedEdge(cdt_edge_pair edge, VertInd iSplitVert);
    VertInd addSplitEdgeVertex(const deps_xy& splitVert, TriInd iT, TriInd iTopo);
    VertInd splitFixedEdgeAt(cdt_edge_pair edge, const deps_xy& splitVert, TriInd iT, TriInd iTopo);

    deps_status m_capStatus = DEPS_OK;
    cdt_flip_stack* m_flipScratch = nullptr;
    cdt_cap_scratch* m_arena = nullptr;
    static_assert(sizeof(deps_xy) == sizeof(cdt_point2));
    static_assert(offsetof(deps_xy, x) == offsetof(cdt_point2, x));
    static_assert(offsetof(deps_xy, y) == offsetof(cdt_point2, y));
    cdt_arena_rows vertices{}, m_vertTris{};
    cdt_cavity_path m_cavity{nullptr, {}, {}, {}, {nullptr, nullptr, 0, 0, 1}};
};

template <typename T>
void Triangulation<T>::insertVertices(const deps_xy* points, size_t count, cdt_bulk_box box)
{
    if(vertices.count) { m_capStatus = DEPS_ERROR; return; }
    if(!cdt_cap_reserve_topology(m_arena, &triangles, &vertices, &m_vertTris, cdt_cap_seed_size(count)))
    { m_capStatus = DEPS_OUT_OF_MEMORY; return; }

    cdt_cap_seed_rows(topologyView(), static_cast<deps_xy*>(vertices.items), points, count, box);
    triangles.count = 1;
    m_vertTris.count = vertices.count = count + nSuperTriangleVertices;
    insertVerticesBulk(nSuperTriangleVertices, box);
    if(m_capStatus != DEPS_OK) return;
    assert(vertices.count == count + nSuperTriangleVertices);
    assert(triangles.count == 2 * count + 1);
}

''' + one_type(edges) + '''
} // namespace CDT

#include "Triangulation.hpp"
#endif
'''


def edge_iteration():
    return '''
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
    const VertInd start = edge.v1, end = edge.v2;
    if(start == end) return;
    const auto mesh = topologyView();
    if(cdt_fan_has_edge(mesh.triangles, mesh.adjacent[start], start, end))
    {
        fixEdge(edge);
        return;
    }

    const auto* points = static_cast<const unsigned char*>(vertices.items);
    const cdt_point2 a = cdt_point_read(points, start), b = cdt_point_read(points, end);
    const double tolerance = cdt_segment_tolerance(a, b);
    const auto hit = cdt_fan_intersect(mesh.triangles, points, mesh.adjacent[start], start, a, b, tolerance);
    if(hit.left == noVertex) { m_capStatus = DEPS_NO_RESULT; return; }
    if(hit.triangle == noNeighbor)
    {
        fixEdge(cdt_edge_pair_make(start, hit.left));
        if(m_capStatus == DEPS_OK && !cdt_cap_push_edge(m_arena, &remaining, cdt_edge_pair_make(hit.left, end)))
            m_capStatus = DEPS_OUT_OF_MEMORY;
        return;
    }

    cdt_cavity_exit pathEnd;
    m_capStatus = cdt_cavity_discover(&m_cavity, mesh.triangles, points, &fixedEdges, edge, hit,
                                     a, b, tolerance, &pathEnd);
    if(m_capStatus != DEPS_OK) return;
    if(pathEnd.after != noNeighbor)
    {
        const VertInd split = splitFixedEdgeAt(pathEnd.edge, {pathEnd.point.x, pathEnd.point.y},
                                              pathEnd.before, pathEnd.after);
        if(m_capStatus == DEPS_OK && (!cdt_cap_push_edge(m_arena, &remaining, cdt_edge_pair_make(start, split)) ||
                                     !cdt_cap_push_edge(m_arena, &remaining, cdt_edge_pair_make(split, end))))
            m_capStatus = DEPS_OUT_OF_MEMORY;
        return;
    }

    auto& reuse = m_cavity.triangles;
    assert(reuse.count >= 2);
    if(mesh.adjacent[start] == reuse.items[0]) cdt_fan_pivot(mesh, start);
    if(mesh.adjacent[pathEnd.end] == reuse.items[reuse.count - 1]) cdt_fan_pivot(mesh, pathEnd.end);
    const auto& left = m_cavity.left;
    const auto& right = m_cavity.right;
    std::reverse(right.items, right.items + right.count);
    const TriInd rootLeft = reuse.items[--reuse.count];
    const TriInd rootRight = reuse.items[--reuse.count];
    m_capStatus = cdt_cavity_fill(mesh, points, left.items, static_cast<unsigned>(left.count),
                                 rootLeft, rootRight, &m_cavity.outer, reuse.items, &reuse.count, &tasks);
    if(m_capStatus != DEPS_OK) return;
    m_capStatus = cdt_cavity_fill(mesh, points, right.items, static_cast<unsigned>(right.count),
                                 rootRight, rootLeft, &m_cavity.outer, reuse.items, &reuse.count, &tasks);
    if(m_capStatus != DEPS_OK) return;
    assert(reuse.count == 0);

    fixEdge(cdt_edge_pair_make(start, pathEnd.end));
    if(m_capStatus == DEPS_OK && pathEnd.end != end &&
       !cdt_cap_push_edge(m_arena, &remaining, cdt_edge_pair_make(pathEnd.end, end)))
        m_capStatus = DEPS_OUT_OF_MEMORY;
}
'''


def cap_implementation(text):
    text = implementation(text)
    live = '''fixEdge splitFixedEdge addSplitEdgeVertex splitFixedEdgeAt insertVertex
ensureDelaunayByEdgeFlips insertVertexInsideTriangle
insertVertexOnEdge walkingSearchTrianglesAt insertVertices_KDTreeBFS'''.split()
    expected = Counter(live)
    blocks = []
    for name, block in method_blocks(text):
        if name not in expected:
            continue
        if name == 'insertVertex' and 'const VertInd walkStart)' not in block:
            continue
        if name == 'fixEdge' and 'const Edge&)' in block:
            continue
        blocks.append((name, block))
    if Counter(name for name, _ in blocks) != expected:
        raise ValueError('staged cap method inventory changed')
    preamble = text[:text.index('namespace CDT')]
    for include in ('deque', 'stdexcept'):
        preamble = replace(preamble, f'#include <{include}>\n', '')
    body = '\n'.join(block for _, block in blocks)
    body = replace(body, '    tryAddVertexToLocator(iSplitVert);\n    if(m_capStatus != DEPS_OK) return noVertex;\n', '')
    body = replace(body, 'fixedEdges.erase(edge);', 'cdt_edge_erase(&fixedEdges, cdt_edge_pair_key(edge));')
    body = replace(body, '    const VertInd iSplitVert = static_cast<VertInd>(vertices.size());\n'
                   '    addNewVertex(splitVert, noNeighbor);',
                   '    const VertInd iSplitVert = static_cast<VertInd>(vertices.count);\n'
                   '    if(!cdt_cap_append_vertex(m_arena, &vertices, &m_vertTris, splitVert))\n'
                   '    { m_capStatus = DEPS_OUT_OF_MEMORY; return noVertex; }')
    # The first bulk batch cannot have any fixed edges. Repair is not the
    # same phase: it must keep the table lookup before the geometry test.
    body = replace(body, 'ensureDelaunayByEdgeFlips(iVert, triStack);',
                   'ensureDelaunayByEdgeFlips<false>(iVert, triStack);')
    body = replace(body, 'ensureDelaunayByEdgeFlips(iSplitVert, triStack);',
                   'ensureDelaunayByEdgeFlips<true>(iSplitVert, triStack);')
    body = replace(body, f'void {CLASS_NAME}::ensureDelaunayByEdgeFlips(',
                   f'template<bool KeepConstraints>\nvoid {CLASS_NAME}::ensureDelaunayByEdgeFlips(')
    start = body.index('\n{\n', body.index('::ensureDelaunayByEdgeFlips('))
    end = body.index('\n}\n', start)
    body = body[:start] + '''
{
    assert(KeepConstraints || fixedEdges.count == 0);
    if(!cdt_flip_delaunay(topologyView(), static_cast<const unsigned char*>(vertices.items),
                         KeepConstraints ? &fixedEdges : nullptr, iV1, &triStack))
        m_capStatus = DEPS_OUT_OF_MEMORY;''' + body[end:]
    preamble = replace(preamble, '#include "cdt_bulk_order.h"',
                       '#include "cdt_bulk_order.h"\n#include "cdt_flips.h"\n#include "cdt_walk.h"')
    start = body.index('\n{\n', body.index('::walkingSearchTrianglesAt('))
    end = body.index('\n}\n', start)
    body = body[:start] + '''
{
    const auto& v = static_cast<const deps_xy*>(vertices.items)[iV];
    const auto parent = static_cast<const unsigned*>(m_vertTris.items)[startVertex];
    const cdt_walk_hit hit = cdt_walk_locate(
        static_cast<const unsigned char*>(vertices.items),
        static_cast<const unsigned char*>(triangles.items), parent, {v.x, v.y});
    return {hit.first, hit.second};''' + body[end:]
    # Claim both consecutive IDs before handing fixed rows and stack to C99.
    for method, fill in (
        ('insertVertexInsideTriangle', 'cdt_triangle_insert_inside(topologyView(), v, iT, first, first + 1, &newTriangles)'),
        ('insertVertexOnEdge', 'cdt_triangle_insert_on_edge(topologyView(), v, iT1, iT2, first, first + 1, &newTriangles)'),
    ):
        start = body.index('\n{\n', body.index(f'::{method}('))
        end = body.index('\n}\n', start)
        body = body[:start] + f'''
{{
    const TriInd first = cdt_cap_claim_triangle_pair(m_arena, &triangles);
    if(first == noNeighbor || !{fill})
        m_capStatus = DEPS_OUT_OF_MEMORY;''' + body[end:]
    body, count = re.subn(r'\bconst Edge (\w+)\(([^;\n]+)\);', r'const Edge \1 = cdt_edge_pair_make(\2);', body)
    if count != 2:
        raise ValueError('staged cap edge constructor inventory changed')
    body = replace(body, 'const Edge& edge', 'cdt_edge_pair edge', 3)
    body = re.sub(r'\bEdge\(', 'cdt_edge_pair_make(', body)
    body = re.sub(r'\bEdge\b', 'cdt_edge_pair', body)
    body = re.sub(r'\.(v[12])\(\)', r'.\1', body)
    body = replace(body, 'V2d<T>', 'deps_xy', 2)
    body = replace(body, 'array<TriInd, 2>', 'std::array<TriInd, 2>', 2)
    body = replace(body, '::insertVertices_KDTreeBFS(', '::insertVerticesBulk(')
    return preamble + 'namespace CDT {\n\n' + one_type(body) + edge_iteration() + '\n} // namespace CDT\n'


def cut(text, start, end):
    first = text.index(start)
    last = text.index(end, first + len(start))
    return text[:first] + text[last:]


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument('output', type=Path, help='new overlay directory below build/')
    args = parser.parse_args()
    out = args.output.resolve()
    if not out.is_relative_to(ROOT / 'build') or out == ROOT / 'build' or out.exists():
        parser.error('output must be a new directory below build/')
    try:
        commit = subprocess.check_output(['git', '-C', str(CDT), 'rev-parse', 'HEAD'], encoding='utf-8').strip()
        dirty = subprocess.check_output(['git', '-C', str(CDT), 'status', '--porcelain', '--', 'CDT/include'],
                                        encoding='utf-8')
        if commit != PIN or dirty:
            raise ValueError('expected clean CDT headers at ' + PIN)
        results = {}
        for name, transform in [('Triangulation.h', cap_header), ('Triangulation.hpp', cap_implementation)]:
            text = (CDT / 'CDT/include' / name).read_text(encoding='utf-8')
            results[name] = transform(text) if transform else text
        out.mkdir(parents=True)
        for name, text in results.items():
            (out / name).write_text(text, encoding='utf-8', newline='\n')
    except (OSError, ValueError, subprocess.CalledProcessError) as error:
        parser.exit(1, f'CDT overlay: {error}\n')


if __name__ == '__main__':
    main()
