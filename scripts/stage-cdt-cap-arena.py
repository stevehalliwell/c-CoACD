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


def cavity_signatures(text):
    text = replace(text, 'const std::vector<VertInd>& poly', 'const cdt_arena_rows<VertInd>& poly', 3)
    text = replace(text, 'std::vector<TriInd>& trianglesToReuse', 'cdt_arena_rows<TriInd>& trianglesToReuse', 2)
    return replace(text, 'unordered_map<Edge, TriInd>& outerTris', 'cdt_edge_table& outerTris', 2)


def task_signatures(text):
    text = replace(text, 'EdgeVec& remaining,', 'cdt_arena_rows<Edge>& remaining,', 2)
    return replace(text, 'std::vector<TriangulatePseudoPolygonTask>&', 'cdt_arena_rows<TriangulatePseudoPolygonTask>&', 4)


def implementation(text):
    # Keep indices and all push orders. Reuse the three cavity lists for
    # sequential constraints, retaining each list's largest slice.
    text = task_signatures(cavity_signatures(text))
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
                   '    auto& outerTris = m_outerTriangles;\n    cdt_edge_clear(&outerTris);')
    text = replace(text, 'outerTris.insert(std::make_pair(e, outer)).second', 'outerTris.insert(e, outer)', 2)
    text = replace(text, '    std::vector<TriInd> intersected(1, iT);\n    std::vector<VertInd> polyL, polyR;',
                   '    auto& intersected = m_cavityTriangles;\n'
                   '    auto& polyL = m_cavityLeft;\n'
                   '    auto& polyR = m_cavityRight;\n'
                   '    intersected.clear();\n'
                   '    polyL.clear();\n'
                   '    polyR.clear();\n'
                   '    intersected.push_back(iT);')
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
    text = replace(text, 'iterations.push_back(make_tuple(\n'
                         '        IndexSizeType(0),\n'
                         '        static_cast<IndexSizeType>(poly.size() - 1),\n'
                         '        iT,\n        iN,\n        Index(0)));',
                   'iterations.push_back({0, static_cast<IndexSizeType>(poly.size() - 1), iT, iN, Index(0)});')
    text = replace(text, '    IndexSizeType iA, iB;\n    TriInd iT, iParent;\n    Index iInParent;\n'
                         '    assert(!iterations.empty());\n'
                         '    tie(iA, iB, iT, iParent, iInParent) = iterations.back();',
                   '    assert(!iterations.empty());\n'
                   '    const auto task = iterations.back();\n'
                   '    const IndexSizeType iA = task.first, iB = task.last;\n'
                   '    const TriInd iT = task.triangle, iParent = task.parent;\n'
                   '    const Index iInParent = task.parentSide;')
    for first, last, side in [('iC', 'iB', 1), ('iA', 'iC', 2)]:
        text = replace(text, f'iterations.push_back(make_tuple({first}, {last}, iNext, iT, Index({side})));',
                       f'iterations.push_back({{{first}, {last}, iNext, iT, Index({side})}});')
    text = replace(text, '    using namespace predicates::adaptive;\n\n'
                         '    // note: for better accuracy',
                   '    static_assert(std::is_same_v<T, double>);\n\n'
                   '    // note: for better accuracy')
    text = replace(text, ' = orient2d(', ' = cdt_orient2d(', 4)
    return bulk_order(storage_status(decline_status(cap_only_metadata(text))))


def check_call(text, code, failure='return;', count=1, continuation=False):
    pattern = re.compile(r'^([ ]+)' + re.escape(code) + r'$', re.M)
    text, found = pattern.subn(lambda m: f'{m[0]}\n{m[1][4:] if continuation else m[1]}'
                                        f'if(m_capStatus != DEPS_OK) {failure}', text)
    if found != count:
        raise ValueError(f'overlay call count mismatch: {code}')
    return text


def check_allocations(text, calls):
    for call in calls:
        pattern = re.compile(r'^([ ]+)' + re.escape(call) + r';$', re.M)
        text, found = pattern.subn(lambda m: f'{m[1]}if(!{call}) {{ m_capStatus = DEPS_OUT_OF_MEMORY; return; }}', text)
        if found != 1:
            raise ValueError(f'overlay allocation count mismatch: {call}')
    return text


def storage_status(text):
    # The arena state is discarded on any failure. Stop at the failing
    # operation and propagate through each caller before reading partial rows.
    start = text.index('\n{\n', text.index('::insertVertex_FlipFixedEdges('))
    end = text.index('\n}\n', start)
    text = text[:start] + '\n{\n    std::abort(); // Only used by unsupported conform-to-edge mode.' + text[end:]
    for message in ('cap arena does not finalize triangulations', 'cap arena requires TryResolve', 'unsupported in cap arena'):
        text = replace(text, f'throw std::logic_error("{message}");', 'std::abort();', 2 if message == 'unsupported in cap arena' else 1)
    text = replace(text, '    throw Error("No triangle was found at position", CDT_SOURCE_LOCATION);', '    return out;')
    text = replace(text, 'throw std::bad_alloc();', '{ m_capStatus = DEPS_OUT_OF_MEMORY; return; }', 9)
    text = replace(text, '    triangles.push_back(t);',
                   '    if(triangles.size() == noNeighbor || !triangles.push_back(t))\n'
                   '    { m_capStatus = DEPS_OUT_OF_MEMORY; return noNeighbor; }')
    for name in ('iNewT1', 'iNewT2', 'iTnew1', 'iTnew2'):
        text = check_call(text, f'const TriInd {name} = addTriangle();')
    text = replace(text, '    addTriangle(\n        Triangle(arr3(VertInd(0), VertInd(1), VertInd(2)), arr3(noNeighbor)));',
                   '    addTriangle(\n        Triangle(arr3(VertInd(0), VertInd(1), VertInd(2)), arr3(noNeighbor)));\n'
                   '    if(m_capStatus != DEPS_OK) return;')
    text = replace(text, '    vertices.push_back(pos);',
                   '    if(vertices.size() >= static_cast<size_t>(std::numeric_limits<int>::max()) || !vertices.push_back(pos))\n'
                   '    { m_capStatus = DEPS_OUT_OF_MEMORY; return; }')
    for code in ('addNewVertex(posV1, TriInd(0));', 'addNewVertex(posV2, TriInd(0));', 'addNewVertex(posV3, TriInd(0));',
                 'fixEdge(half1);', 'fixEdge(edgePart, originalEdge);'):
        text = check_call(text, code, count=2 if code.endswith(', originalEdge);') else 1)
    for code in ('addNewVertex(splitVert, noNeighbor);', 'insertVertexOnEdge(iSplitVert, iT, iTopo, triStack);',
                 'tryAddVertexToLocator(iSplitVert);', 'ensureDelaunayByEdgeFlips(iSplitVert, triStack);',
                 'const VertInd iSplitVert = addSplitEdgeVertex(splitVert, iT, iTopo);'):
        text = check_call(text, code, 'return noVertex;')
    text = replace(text, '    return iSplitVert;\n}\n\ntemplate <typename T, typename TNearPointLocator>\nvoid Triangulation<T, TNearPointLocator>::fixEdge(',
                   '    return m_capStatus == DEPS_OK ? iSplitVert : noVertex;\n}\n\n'
                   'template <typename T, typename TNearPointLocator>\nvoid Triangulation<T, TNearPointLocator>::fixEdge(')
    text = check_call(text, 'splitFixedEdgeAt(Edge(iVL, iVR), newV, iT, iTopo);', continuation=True)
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
    for ends in ('iA, iVL', 'iA, iVR', 'polyL.back(), iB', 'polyR.back(), iB'):
        text = replace(text, f'    outerTris[Edge({ends})] = edgeNeighbor(t, {ends});',
                       f'    if(!cdt_edge_assign(&outerTris, cdt_edge_key({ends}), edgeNeighbor(t, {ends})))\n'
                       '    { m_capStatus = DEPS_OUT_OF_MEMORY; return; }')
    text = replace(text, '            if(!outerTris.insert(e, outer))\n'
                         '                outerTris.at(e) = noNeighbor; // hanging edge detected',
                   '            uint32_t* slot;\n'
                   '            const int inserted = cdt_edge_insert(&outerTris, cdt_edge_pair_key(e), outer, &slot);\n'
                   '            if(inserted < 0) { m_capStatus = DEPS_OUT_OF_MEMORY; return; }\n'
                   '            if(!inserted) *slot = noNeighbor; // hanging edge detected', 2)
    for ends in ('b, c', 'c, a'):
        text = replace(text, f'        const Edge outerEdge({ends});\n'
                       '        const TriInd outerTri = outerTris.at(outerEdge);',
                       f'        auto* const outer = cdt_edge_find(outerTris, cdt_edge_key({ends}));\n'
                       '        if(!outer) { m_capStatus = DEPS_ERROR; return; }\n'
                       '        const TriInd outerTri = *outer;')
    text = replace(text, '            outerTris.at(outerEdge) = iT;', '            *outer = iT;', 2)
    for side, tri, other in [('L', 'iTL', 'iTR'), ('R', 'iTR', 'iTL')]:
        text = check_call(text, f'poly{side}, outerTris, {tri}, {other}, intersected, tppIterations);', continuation=True)
    text = check_call(text, 'poly, outerTris, trianglesToReuse, iterations);', continuation=True)
    return check_allocations(text, [
        'm_vertTris.push_back(iT)', 'remaining.push_back(Edge(iVL, iB))', 'intersected.push_back(iT)',
        'polyL.reserve(2)', 'polyR.reserve(2)', 'polyL.push_back(iA)', 'polyL.push_back(iVL)',
        'polyR.push_back(iA)', 'polyR.push_back(iVR)', 'remaining.push_back(Edge(iA, iNewVert))',
        'remaining.push_back(Edge(iNewVert, iB))', 'polyL.push_back(iVopo)', 'polyR.push_back(iVopo)',
        'intersected.push_back(iTopo)', 'polyL.push_back(iB)', 'polyR.push_back(iB)',
        'remaining.push_back(Edge(iB, edge.v2()))', 'remaining.push_back(edge)',
        'iterations.push_back({0, static_cast<IndexSizeType>(poly.size() - 1), iT, iN, Index(0)})',
        'iterations.push_back({iC, iB, iNext, iT, Index(1)})', 'iterations.push_back({iA, iC, iNext, iT, Index(2)})',
    ])


def decline_status(text):
    # These sentinels are outside the valid vertex/triangle ID range. An
    # on-constraint vertex already returns noNeighbor for the triangle alone.
    text = replace(text, '    throw Error(\n'
                         '        "Could not find vertex triangle intersected by an edge.",\n'
                         '        CDT_SOURCE_LOCATION);',
                   '    return make_tuple(noNeighbor, noVertex, noVertex);')
    text = replace(text, '    tie(iT, iVL, iVR) = intersectedTriangle(iA, a, b, distanceTolerance);',
                   '    tie(iT, iVL, iVR) = intersectedTriangle(iA, a, b, distanceTolerance);\n'
                   '    if(iVL == noVertex) { m_capStatus = DEPS_NO_RESULT; return; }')
    text = replace(text, '        insertEdgeIteration(edge, originalEdge, remaining, tppIterations);',
                   '        insertEdgeIteration(edge, originalEdge, remaining, tppIterations);\n'
                   '        if(m_capStatus != DEPS_OK) return;')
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
    start = text.index('        case IntersectingConstraintEdges::NotAllowed:')
    end = text.index('        case IntersectingConstraintEdges::TryResolve:', start)
    text = text[:start] + ('        case IntersectingConstraintEdges::NotAllowed:\n'
                           '            throw std::logic_error("cap arena requires TryResolve");\n') + text[end:]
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
    start = text.index('\n{\n', text.index('::insertVertices_KDTreeBFS('))
    end = text.index('\n}\n', start)
    return text[:start] + '''
{
    static_assert(std::is_same_v<T, double> && std::is_same_v<VertInd, unsigned>);
    static_assert(std::is_standard_layout_v<V2d<T>>);
    const unsigned count = static_cast<unsigned>(vertices.size()) - superGeomVertCount;
    if (!count) return;
    auto& arena = *vertices.arena;
    const size_t mark = arena.used;
    const unsigned capacity = cdt_bulk_capacity(count);
    auto* ids = static_cast<unsigned*>(cdt_cap_take(&arena, count, sizeof(unsigned), alignof(unsigned)));
    auto* tasks = static_cast<cdt_bulk_task*>(cdt_cap_take(&arena, capacity, sizeof(cdt_bulk_task), alignof(cdt_bulk_task)));
    if (!ids || !tasks) { m_capStatus = DEPS_OUT_OF_MEMORY; return; }
    // Start lifetimes of trivial rows without initializing unused slots.
    std::uninitialized_default_construct_n(ids, count);
    std::uninitialized_default_construct_n(tasks, capacity);
    const size_t reservedEnd = arena.used;
    const auto* points = reinterpret_cast<const unsigned char*>(vertices.begin());
    const cdt_axis_view axes[2] = {{points, sizeof(V2d<T>), offsetof(V2d<T>, x)},
                                  {points, sizeof(V2d<T>), offsetof(V2d<T>, y)}};
    cdt_bulk_order order;
    if (!cdt_bulk_begin(&order, ids, count, tasks, capacity, superGeomVertCount, count,
                        {{box.min.x, box.min.y}, {box.max.x, box.max.y}}, axes))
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
    methods = {name: block for name, block in method_blocks(text) if name in ('insertVertices', 'insertEdges')}
    vertices = methods['insertVertices']
    start = vertices.index('    if(isFinalized())')
    end = vertices.index('    std::size_t capacityTriangles', start)
    vertices = vertices[:start] + '''    if(!this->vertices.empty()) { m_capStatus = DEPS_ERROR; return; }
    const std::size_t nNewVertices = std::distance(first, last);
    const std::size_t exactCapacityTriangles = 2 * nNewVertices + 1;
    const std::size_t exactCapacityVertices = nNewVertices + nSuperTriangleVertices;
''' + vertices[end:]
    vertices = replace(vertices, '    const bool isOverPreAllocated =\n'
                       '        m_intersectingEdgesStrategy ==\n'
                       '            IntersectingConstraintEdges::TryResolve &&\n'
                       '        nNewVertices >= overAllocationVerticesThreshold;',
                       '    const bool isOverPreAllocated = nNewVertices >= overAllocationVerticesThreshold;')
    start = vertices.index('    Box2d<T> box;')
    end = vertices.index('    for(TVertexIter it = first;', start)
    vertices = vertices[:start] + '''    Box2d<T> box;
    box.envelopPoints(first, last, getX, getY);
    addSuperTriangle(box);
    if(m_capStatus != DEPS_OK) return;

''' + vertices[end:]
    start = vertices.index('    for(TVertexIter it = first;')
    end = vertices.index('    // make sure pre-allocation was correct', start)
    vertices = vertices[:start] + '''    for(TVertexIter it = first; it != last; ++it)
    {
        addNewVertex(V2d<T>(getX(*it), getY(*it)), noNeighbor);
        if(m_capStatus != DEPS_OK) return;
    }

    insertVertices_KDTreeBFS(nSuperTriangleVertices, box);
    if(m_capStatus != DEPS_OK) return;

''' + vertices[end:]
    vertices = check_allocations(vertices, ['triangles.reserve(capacityTriangles)', 'vertices.reserve(capacityVertices)',
                                           'm_vertTris.reserve(capacityVertices)'])
    edges = methods['insertEdges']
    start = edges.index('    if(isFinalized())')
    end = edges.index('    for(; first != last; ++first)', start)
    edges = edges[:start] + '''    cdt_arena_rows<TriangulatePseudoPolygonTask> tppIterations{vertices.arena};
    cdt_arena_rows<cdt_edge_pair> remaining{vertices.arena};
''' + edges[end:]
    edges = replace(edges, ' + m_nTargetVerts)', ' + nSuperTriangleVertices)', 2)
    edges = replace(edges, '        insertEdge(edge, edge, remaining, tppIterations);',
                    '        insertEdge(edge, remaining, tppIterations);\n'
                    '        if(m_capStatus != DEPS_OK) return;')
    edges = replace(edges, '        const Edge edge(', '        const cdt_edge_pair edge = cdt_edge_pair_make(')
    notice = text.split('#ifndef', 1)[0]
    return notice + '''#ifndef COACD_STAGED_CAP_TRIANGULATION_H
#define COACD_STAGED_CAP_TRIANGULATION_H

#include "CDTUtils.h"
#include "cdt_edge_table.h"
#include "cdt_arena_rows.h"
#include "cdt_triangle_rows.h"
#include "deps.h"
#include <iterator>
#include <type_traits>

namespace CDT {

template<typename T>
class Triangulation {
public:
    cdt_arena_rows<V2d<T>> vertices;
    cdt_arena_rows<Triangle> triangles;
    cdt_edge_table fixedEdges{nullptr, nullptr, 0, 0, 1};

    void setCapScratch(cdt_flip_stack& flip, cdt_cap_scratch& arena)
    {
        m_flipScratch = &flip;
        vertices.arena = triangles.arena = m_vertTris.arena = &arena;
        m_cavityTriangles.arena = m_cavityLeft.arena = m_cavityRight.arena = &arena;
        fixedEdges.arena = m_outerTriangles.arena = &arena;
    }
    deps_status capStatus() const { return m_capStatus; }

    template<class It, class X, class Y> void insertVertices(It first, It last, X getX, Y getY);
    template<class It, class A, class B> void insertEdges(It first, It last, A getStart, B getEnd);

private:
    struct TriangulatePseudoPolygonTask {
        IndexSizeType first, last;
        TriInd triangle, parent;
        Index parentSide;
    };
    using Tasks = cdt_arena_rows<TriangulatePseudoPolygonTask>;
    void addSuperTriangle(const Box2d<T>& box);
    void addNewVertex(const V2d<T>& pos, TriInd iT);
    TriInd addTriangle(const Triangle& t);
    TriInd addTriangle();
    void insertVertices_KDTreeBFS(VertInd superGeomVertCount, Box2d<T> box);
    void insertVertex(VertInd iVert, VertInd walkStart);
    void insertVertexInsideTriangle(VertInd v, TriInd iT, cdt_flip_stack& newTriangles);
    void insertVertexOnEdge(VertInd v, TriInd iT1, TriInd iT2, cdt_flip_stack& newTriangles);
    array<TriInd, 2> walkingSearchTrianglesAt(VertInd iV, VertInd startVertex) const;
    template<bool KeepConstraints> void ensureDelaunayByEdgeFlips(VertInd iV1, cdt_flip_stack& triStack);
    cdt_topology_view topologyView()
    {
        return {reinterpret_cast<unsigned char*>(triangles.begin()), m_vertTris.begin()};
    }
    void changeNeighbor(TriInd iT, VertInd iVedge1, VertInd iVedge2, TriInd newNeighbor);
    void setAdjacentTriangle(VertInd v, TriInd t);

    void insertEdge(cdt_edge_pair edge, cdt_arena_rows<cdt_edge_pair>& remaining, Tasks& tppIterations);
    void insertEdgeIteration(cdt_edge_pair edge, cdt_arena_rows<cdt_edge_pair>& remaining, Tasks& tppIterations);
    void fixEdge(cdt_edge_pair edge);
    void splitFixedEdge(cdt_edge_pair edge, VertInd iSplitVert);
    VertInd addSplitEdgeVertex(const V2d<T>& splitVert, TriInd iT, TriInd iTopo);
    VertInd splitFixedEdgeAt(cdt_edge_pair edge, const V2d<T>& splitVert, TriInd iT, TriInd iTopo);
    void triangulatePseudoPolygon(const cdt_arena_rows<VertInd>& poly, cdt_edge_table& outerTris,
                                  TriInd iT, TriInd iN, cdt_arena_rows<TriInd>& trianglesToReuse, Tasks& iterations);
    void triangulatePseudoPolygonIteration(const cdt_arena_rows<VertInd>& poly, cdt_edge_table& outerTris,
                                           cdt_arena_rows<TriInd>& trianglesToReuse, Tasks& iterations);
    IndexSizeType findDelaunayPoint(const cdt_arena_rows<VertInd>& poly, IndexSizeType iA, IndexSizeType iB) const;

    deps_status m_capStatus = DEPS_OK;
    cdt_flip_stack* m_flipScratch = nullptr;
    static_assert(std::is_same_v<TriInd, unsigned> && std::is_same_v<VertInd, unsigned>);
    static_assert(noNeighbor == UINT_MAX && noVertex == UINT_MAX);
    static_assert(std::is_standard_layout_v<Triangle> && std::is_trivially_copyable_v<Triangle>);
    static_assert(sizeof(Triangle) == sizeof(cdt_triangle_row));
    static_assert(sizeof(VerticesArr3) == sizeof(cdt_triangle_row::vertices));
    static_assert(sizeof(NeighborsArr3) == sizeof(cdt_triangle_row::neighbors));
    static_assert(offsetof(Triangle, vertices) == offsetof(cdt_triangle_row, vertices));
    static_assert(offsetof(Triangle, neighbors) == offsetof(cdt_triangle_row, neighbors));
    cdt_arena_rows<TriInd> m_cavityTriangles, m_vertTris;
    cdt_arena_rows<VertInd> m_cavityLeft, m_cavityRight;
    cdt_edge_table m_outerTriangles{nullptr, nullptr, 0, 0, 1};
};

''' + one_type(vertices + '\n' + edges) + '''
} // namespace CDT

#include "Triangulation.hpp"
#endif
'''


def cap_implementation(text):
    text = implementation(text)
    live = '''addTriangle fixEdge splitFixedEdge addSplitEdgeVertex splitFixedEdgeAt
insertEdgeIteration insertEdge addSuperTriangle addNewVertex insertVertex
ensureDelaunayByEdgeFlips insertVertexInsideTriangle
insertVertexOnEdge walkingSearchTrianglesAt changeNeighbor triangulatePseudoPolygon
triangulatePseudoPolygonIteration findDelaunayPoint insertVertices_KDTreeBFS setAdjacentTriangle'''.split()
    expected = Counter(live + ['addTriangle'])
    blocks = []
    for name, block in method_blocks(text):
        if name not in expected:
            continue
        if name == 'insertVertex' and 'const VertInd walkStart)' not in block:
            continue
        if name == 'fixEdge' and 'const Edge&)' in block:
            continue
        if name == 'changeNeighbor' and 'const TriInd oldNeighbor' in block:
            continue
        blocks.append((name, block))
    if Counter(name for name, _ in blocks) != expected:
        raise ValueError('staged cap method inventory changed')
    helper_start = text.rindex('namespace detail', 0, text.index('T lerp('))
    helper_end = text.index('} // namespace detail', helper_start) + len('} // namespace detail')
    preamble = text[:text.index('namespace CDT')]
    for include in ('deque', 'stdexcept'):
        preamble = replace(preamble, f'#include <{include}>\n', '')
    body = text[helper_start:helper_end] + '\n\n' + '\n'.join(block for _, block in blocks)
    body = replace(body, '    tryAddVertexToLocator(iSplitVert);\n    if(m_capStatus != DEPS_OK) return noVertex;\n', '')
    body = replace(body, '    m_nTargetVerts = nSuperTriangleVertices;\n    m_superGeomType = SuperGeometryType::SuperTriangle;\n\n', '')
    body = replace(body, '    if(m_vertexInsertionOrder != VertexInsertionOrder::Auto)\n'
                   '    {\n        if(!m_nearPtLocator.initialize(vertices)) m_capStatus = DEPS_OUT_OF_MEMORY;\n    }\n', '')
    body = replace(body, '    const T distanceTolerance =\n'
                   '        m_minDistToConstraintEdge == T(0)\n'
                   '            ? T(0)\n'
                   '            : m_minDistToConstraintEdge * distance(a, b);',
                   '    const T distanceTolerance = T(5e-17) * distance(a, b);')
    body = replace(body, '    if(hasEdge(iA, iB))',
                   '    const auto* rows = reinterpret_cast<const unsigned char*>(triangles.begin());\n'
                   '    if(cdt_fan_has_edge(rows, m_vertTris[iA], iA, iB))')
    body = replace(body, '    TriInd iT;\n'
                   "    // Note: 'L' is left and 'R' is right of the inserted constraint edge\n"
                   '    VertInd iVL, iVR;\n'
                   '    tie(iT, iVL, iVR) = intersectedTriangle(iA, a, b, distanceTolerance);',
                   '    const cdt_fan_hit hit = cdt_fan_intersect(\n'
                   '        rows, reinterpret_cast<const unsigned char*>(vertices.begin()),\n'
                   '        m_vertTris[iA], iA, {a.x, a.y}, {b.x, b.y}, distanceTolerance);\n'
                   '    TriInd iT = hit.triangle;\n'
                   '    VertInd iVL = hit.left, iVR = hit.right;')
    for vertex in ('iA', 'iB'):
        body = replace(body, f'pivotVertexTriangleCW({vertex});', f'cdt_fan_pivot(topologyView(), {vertex});')
    start = body.index('        switch(m_intersectingEdgesStrategy)')
    keep = body.index('            // split edge at the intersection of two constraint edges', start)
    end = body.index('        case IntersectingConstraintEdges::DontCheck:', keep)
    end_switch = body.index('\n\n        const PtLineLocation', end)
    body = body[:start] + ('        const Edge crossed = cdt_edge_pair_make(iVL, iVR);\n'
                           '        if(cdt_edge_find(fixedEdges, cdt_edge_pair_key(crossed)))\n'
                           '        {\n') + body[keep:end] + body[end_switch:]
    body = replace(body, 'splitFixedEdgeAt(Edge(iVL, iVR), newV, iT, iTopo);',
                   'splitFixedEdgeAt(crossed, newV, iT, iTopo);')
    body = replace(body, 'fixedEdges.erase(edge);', 'cdt_edge_erase(&fixedEdges, cdt_edge_pair_key(edge));')
    body = replace(body, '    const Edge originalEdge,\n', '', 2)
    body = replace(body, ', originalEdge)', ')', 4)
    body = replace(body, 'insertEdgeIteration(edge, originalEdge, remaining, tppIterations);',
                   'insertEdgeIteration(edge, remaining, tppIterations);')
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
    if(!cdt_flip_delaunay(topologyView(), reinterpret_cast<const unsigned char*>(vertices.begin()),
                         KeepConstraints ? &fixedEdges : nullptr, iV1, &triStack))
        m_capStatus = DEPS_OUT_OF_MEMORY;''' + body[end:]
    preamble = replace(preamble, '#include "cdt_bulk_order.h"',
                       '#include "cdt_bulk_order.h"\n#include "cdt_constraint_fan.h"\n'
                       '#include "cdt_flips.h"\n#include "cdt_walk.h"')
    start = body.index('\n{\n', body.index('::walkingSearchTrianglesAt('))
    end = body.index('\n}\n', start)
    body = body[:start] + '''
{
    static_assert(std::is_same_v<T, double>);
    static_assert(std::is_standard_layout_v<V2d<T>> && sizeof(V2d<T>) == sizeof(cdt_point2));
    static_assert(offsetof(V2d<T>, x) == offsetof(cdt_point2, x));
    static_assert(offsetof(V2d<T>, y) == offsetof(cdt_point2, y));
    const auto& v = vertices[iV];
    const cdt_walk_hit hit = cdt_walk_locate(
        reinterpret_cast<const unsigned char*>(vertices.begin()),
        reinterpret_cast<const unsigned char*>(triangles.begin()), m_vertTris[startVertex], {v.x, v.y});
    return {hit.first, hit.second};''' + body[end:]
    # Reserve both new slots before handing fixed rows and stack to C99.
    for method, marker, replacement in (
        ('insertVertexInsideTriangle', '    Triangle& t = triangles[iT];',
         '    if(!cdt_triangle_insert_inside(topologyView(), v, iT, iNewT1, iNewT2, &newTriangles))\n'
         '        m_capStatus = DEPS_OUT_OF_MEMORY;'),
        ('insertVertexOnEdge', '    Triangle& t1 = triangles[iT1];',
         '    if(!cdt_triangle_insert_on_edge(topologyView(), v, iT1, iT2, iTnew1, iTnew2, &newTriangles))\n'
         '        m_capStatus = DEPS_OUT_OF_MEMORY;'),
    ):
        start = body.index(marker, body.index(f'::{method}('))
        end = body.index('\n}\n', start)
        body = body[:start] + replacement + body[end:]
    body, count = re.subn(r'\bconst Edge (\w+)\(([^;\n]+)\);', r'const Edge \1 = cdt_edge_pair_make(\2);', body)
    if count != 6:
        raise ValueError('staged cap edge constructor inventory changed')
    body = replace(body, 'const Edge& edge', 'cdt_edge_pair edge', 3)
    body = re.sub(r'\bEdge\(', 'cdt_edge_pair_make(', body)
    body = re.sub(r'\bEdge\b', 'cdt_edge_pair', body)
    body = re.sub(r'\.(v[12])\(\)', r'.\1', body)
    return preamble + 'namespace CDT {\n\n' + one_type(body) + '\n} // namespace CDT\n'


def cut(text, start, end):
    first = text.index(start)
    last = text.index(end, first + len(start))
    return text[:first] + text[last:]


def utils_header(text):
    # Only the staged cap uses these declarations. The pinned oracle keeps
    # the full utilities (including its own hash and generic collections).
    for first, last in (
        ('/// X- coordinate getter for V2d', '#ifdef CDT_USE_64_BIT_INDEX_TYPE'),
        ('    /// Envelop box around a point\n', '    /// Envelop box around a point with given coordinates'),
        ('    /// Envelop box around a collection of points\n', '};\n\n/// Edge connecting'),
        ('/// Edge connecting two vertices', '/// Triangulation triangle'),
        ('    /// Next triangle adjacent to a vertex', '    /// Check if triangle contains a vertex'),
        ('typedef std::vector<Triangle> TriangleVec;', '/// Relative location of point to a line'),
        ('/// Check if point a lies inside of, outside of, or on an edge of a triangle',
         "/// Index of triangle's neighbor opposed to a vertex"),
        ('/// If triangle has a given vertex return vertex-index', '/// Given triangle and a vertex'),
        ('/// Test if two vertices share at least one common triangle', '/// Distance between two 2D points'),
        ('/// Squared distance between two 2D points', "/// Check if any of triangle's vertices"),
        ('//*****************************************************************************\n// Specialize hash functions', '#endif // header guard'),
    ):
        text = cut(text, first, last)
    text = replace(text, 'typedef std::vector<TriInd> TriIndVec;  ///< Vector of triangle indices\n', '')
    for namespace in ('std', 'boost'):
        for name in ('get', 'make_tuple', 'tie', 'tuple', 'unordered_map', 'unordered_set'):
            text = replace(text, f'using {namespace}::{name};\n', '')
    for header in ('<functional>', '<tuple>', '<unordered_map>', '<unordered_set>', '<vector>',
                   '<boost/functional/hash.hpp>', '<boost/tuple/tuple.hpp>',
                   '<boost/unordered_map.hpp>', '<boost/unordered_set.hpp>'):
        text = replace(text, f'#include {header}\n', '')
    return text


def utils(text):
    text = replace(text, '#include "predicates.h" // robust predicates: orient, in-circle',
                   '#include "cdt_predicates.h"\n#include <type_traits>')
    text = replace(text, '    return predicates::adaptive::orient2d(v1.x, v1.y, v2.x, v2.y, p.x, p.y);',
                   '    static_assert(std::is_same_v<T, double>);\n'
                   '    return cdt_orient2d(v1.x, v1.y, v2.x, v2.y, p.x, p.y);')
    text = replace(text, '    return incircle(v1.x, v1.y, v2.x, v2.y, v3.x, v3.y, p.x, p.y) > T(0);',
                   '    static_assert(std::is_same_v<T, double>);\n'
                   '    return cdt_incircle(v1.x, v1.y, v2.x, v2.y, v3.x, v3.y, p.x, p.y) > T(0);')
    text = replace(text, '    using namespace predicates::adaptive;\n', '', 2)
    text = replace(text, '\n#include <stdexcept>\n', '')
    for first, last in (
        ('CDT_INLINE_IF_HEADER_ONLY Index ccw(', 'template <typename T>\nT orient2D'),
        ('template <typename T>\nPtTriLocation::Enum locatePointTriangle(',
         'CDT_INLINE_IF_HEADER_ONLY Index\nopposedTriangleInd('),
        ('CDT_INLINE_IF_HEADER_ONLY Index\nvertexInd(', 'CDT_INLINE_IF_HEADER_ONLY TriInd\nopposedTriangle('),
        ('CDT_INLINE_IF_HEADER_ONLY\nbool verticesShareEdge(', 'template <typename T>\nT distanceSquared(const T ax'),
        ('template <typename T>\nT distanceSquared(const V2d<T>&', 'bool touchesSuperTriangle('),
    ):
        text = cut(text, first, last)
    return text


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
        for name, transform in [('Triangulation.h', cap_header), ('Triangulation.hpp', cap_implementation),
                                ('CDTUtils.h', utils_header), ('CDTUtils.hpp', utils)]:
            text = (CDT / 'CDT/include' / name).read_text(encoding='utf-8')
            results[name] = transform(text) if transform else text
        out.mkdir(parents=True)
        for name, text in results.items():
            (out / name).write_text(text, encoding='utf-8', newline='\n')
    except (OSError, ValueError, subprocess.CalledProcessError) as error:
        parser.exit(1, f'CDT overlay: {error}\n')


if __name__ == '__main__':
    main()
