#!/usr/bin/env python3
"""Stage the pinned CDT cap arena overlay for the replay probe."""
import argparse
from pathlib import Path
import subprocess

ROOT = Path(__file__).resolve().parents[1]
CDT = ROOT / '3rd/cdt'
PIN = 'ec03b309fd18102ab1da069f2edf3b37be5d1fb3'


def replace(text, old, new, count=1):
    if text.count(old) != count:
        raise ValueError(f'overlay does not match pinned source: {old.splitlines()[0]}')
    return text.replace(old, new)


def header(text):
    text = replace(text, '#include "LocatorKDTree.h"',
                   '#include "LocatorKDTree.h"\n#include "cdt_arena_edges.h"\n#include "cdt_flip_stack.h"')
    text = replace(text, '    typedef std::vector<V2d<T> > V2dVec;',
                   '    void setCapScratch(cdt_flip_stack& flip, cdt_cap_scratch& arena)\n'
                   '    {\n'
                   '        m_flipScratch = &flip;\n'
                   '        vertices.arena = triangles.arena = m_vertTris.arena = &arena;\n'
                   '        m_cavityTriangles.arena = m_cavityLeft.arena = m_cavityRight.arena = &arena;\n'
                   '        fixedEdges.table.arena = m_outerTriangles.table.arena = &arena;\n'
                   '    }\n\n'
                   '    typedef cdt_arena_rows<V2d<T> > V2dVec;')
    text = replace(text, '    TriangleVec triangles;', '    cdt_arena_rows<Triangle> triangles;')
    text = replace(text, '    EdgeUSet fixedEdges;', '    cdt_arena_edges<Edge> fixedEdges;')
    text = replace(text, '    TriIndVec m_vertTris;', '    cdt_arena_rows<TriInd> m_vertTris;')
    text = replace(text, 'TriIndVec& VertTrisInternal()', 'cdt_arena_rows<TriInd>& VertTrisInternal()', 2)
    text = replace(text, '    TNearPointLocator m_nearPtLocator;',
                   '    cdt_flip_stack* m_flipScratch = nullptr;\n'
                   '    cdt_arena_rows<TriInd> m_cavityTriangles;\n'
                   '    cdt_arena_rows<VertInd> m_cavityLeft, m_cavityRight;\n'
                   '    cdt_arena_edges<Edge> m_outerTriangles;\n'
                   '    TNearPointLocator m_nearPtLocator;')
    text = cavity_signatures(text)
    text = replace(text, 'std::stack<TriInd>& triStack', 'cdt_flip_stack& triStack')
    text = replace(text, '    std::stack<TriInd> insertVertexInsideTriangle(VertInd v, TriInd iT);',
                   '    void insertVertexInsideTriangle(VertInd v, TriInd iT, cdt_flip_stack& newTriangles);')
    return replace(text, '    std::stack<TriInd> insertVertexOnEdge(VertInd v, TriInd iT1, TriInd iT2);',
                   '    void insertVertexOnEdge(VertInd v, TriInd iT1, TriInd iT2, cdt_flip_stack& newTriangles);')


def cavity_signatures(text):
    text = replace(text, 'const std::vector<VertInd>& poly', 'const cdt_arena_rows<VertInd>& poly', 3)
    text = replace(text, 'std::vector<TriInd>& trianglesToReuse', 'cdt_arena_rows<TriInd>& trianglesToReuse', 2)
    return replace(text, 'unordered_map<Edge, TriInd>& outerTris', 'cdt_arena_edges<Edge>& outerTris', 2)


def implementation(text):
    # Keep indices and all push orders. Reuse the three cavity lists for
    # sequential constraints, retaining each list's largest slice.
    text = cavity_signatures(text)
    text = replace(text, 'TriIndVec& Triangulation<T, TNearPointLocator>::VertTrisInternal()',
                   'cdt_arena_rows<TriInd>& Triangulation<T, TNearPointLocator>::VertTrisInternal()', 2)
    # Cap output scans ordered rows and does not finalize or iterate the
    # fixed-edge set. Do not port the unrelated topology-finalization path.
    start = text.index('    m_vertTris = TriIndVec();')
    end = text.index('\n}\n\ntemplate <typename T, typename TNearPointLocator>\n'
                     'void Triangulation<T, TNearPointLocator>::initializedWithCustomSuperGeometry()', start)
    text = text[:start] + '    throw std::logic_error("cap arena does not finalize triangulations");' + text[end:]
    text = replace(text, 'fixedEdges.count(', 'fixedEdges.contains(', 9)
    text = replace(text, 'fixedEdges.insert(edge).second', 'fixedEdges.insert(edge)')
    text = replace(text, '            if(!fixedEdges.empty() &&\n'
                         '               fixedEdges.find(flippedEdge) != fixedEdges.end())',
                   '            if(fixedEdges.contains(flippedEdge))')
    text = replace(text, '    unordered_map<Edge, TriInd> outerTris;',
                   '    auto& outerTris = m_outerTriangles;\n    outerTris.clear();')
    text = replace(text, 'outerTris.insert(std::make_pair(e, outer)).second', 'outerTris.insert(e, outer)', 2)
    text = replace(text, '    std::vector<TriInd> intersected(1, iT);\n    std::vector<VertInd> polyL, polyR;',
                   '    auto& intersected = m_cavityTriangles;\n'
                   '    auto& polyL = m_cavityLeft;\n'
                   '    auto& polyR = m_cavityRight;\n'
                   '    intersected.clear();\n'
                   '    polyL.clear();\n'
                   '    polyR.clear();\n'
                   '    intersected.push_back(iT);')
    text = replace(text, 'const std::vector<V2d<T> >& m_vertices;',
                   'const cdt_arena_rows<V2d<T> >& m_vertices;', 2)
    for axis in ('x', 'y'):
        text = replace(text, f'less_than_{axis}(const std::vector<V2d<T> >& vertices)',
                       f'less_than_{axis}(const cdt_arena_rows<V2d<T> >& vertices)')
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
    return text


def locator(text):
    text = replace(text, 'const std::vector<V2d<TCoordType> >& points',
                   'const cdt_arena_rows<V2d<TCoordType> >& points', 3)
    return replace(text, 'typename std::vector<V2d_t>::const_iterator Cit',
                   'typename cdt_arena_rows<V2d_t>::const_iterator Cit')


def kd_tree(text):
    # Only the external point view changes; tree nodes and nearest traversal
    # storage and decisions are still the vendor implementation.
    text = replace(text, '#include "CDTUtils.h"', '#include "CDTUtils.h"\n#include "cdt_arena_rows.h"')
    return replace(text, 'const std::vector<point_type>& points',
                   'const cdt_arena_rows<point_type>& points', 3)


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
        for name, transform in [('Triangulation.h', header), ('Triangulation.hpp', implementation),
                                ('LocatorKDTree.h', locator), ('KDTree.h', kd_tree)]:
            text = (CDT / 'CDT/include' / name).read_text(encoding='utf-8')
            results[name] = transform(text)
        out.mkdir(parents=True)
        for name, text in results.items():
            (out / name).write_text(text, encoding='utf-8', newline='\n')
    except (OSError, ValueError, subprocess.CalledProcessError) as error:
        parser.exit(1, f'CDT overlay: {error}\n')


if __name__ == '__main__':
    main()
