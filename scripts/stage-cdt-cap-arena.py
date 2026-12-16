#!/usr/bin/env python3
"""Stage the pinned CDT cap arena overlay for the replay probe."""
import argparse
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


def header(text):
    text = replace(text, '#include "LocatorKDTree.h"',
                   '#include "LocatorKDTree.h"\n#include "cdt_arena_edges.h"\n'
                   '#include "cdt_arena_queue.h"\n#include "cdt_flip_stack.h"\n#include "deps.h"')
    text = replace(text, '    typedef std::vector<V2d<T> > V2dVec;',
                   '    void setCapScratch(cdt_flip_stack& flip, cdt_cap_scratch& arena)\n'
                   '    {\n'
                   '        m_flipScratch = &flip;\n'
                   '        vertices.arena = triangles.arena = m_vertTris.arena = &arena;\n'
                   '        m_cavityTriangles.arena = m_cavityLeft.arena = m_cavityRight.arena = &arena;\n'
                   '        fixedEdges.table.arena = m_outerTriangles.table.arena = &arena;\n'
                   '    }\n\n'
                   '    deps_status capStatus() const { return m_capStatus; }\n\n'
                   '    typedef cdt_arena_rows<V2d<T> > V2dVec;')
    text = replace(text, '    TriangleVec triangles;', '    cdt_arena_rows<Triangle> triangles;')
    text = replace(text, '    EdgeUSet fixedEdges;', '    cdt_arena_edges<Edge> fixedEdges;')
    start = text.index('    /** Stores count of overlapping boundaries')
    end = text.index('    /*____ API _____*/', start)
    text = text[:start] + text[end:]
    text = replace(text, '    TriIndVec m_vertTris;', '    cdt_arena_rows<TriInd> m_vertTris;')
    text = replace(text, 'TriIndVec& VertTrisInternal()', 'cdt_arena_rows<TriInd>& VertTrisInternal()', 2)
    text = replace(text, '    TNearPointLocator m_nearPtLocator;',
                   '    deps_status m_capStatus = DEPS_OK;\n'
                   '    cdt_flip_stack* m_flipScratch = nullptr;\n'
                   '    cdt_arena_rows<TriInd> m_cavityTriangles;\n'
                   '    cdt_arena_rows<VertInd> m_cavityLeft, m_cavityRight;\n'
                   '    cdt_arena_edges<Edge> m_outerTriangles;\n'
                   '    TNearPointLocator m_nearPtLocator;')
    text = task_signatures(cavity_signatures(text))
    text = replace(text, '    typedef tuple<IndexSizeType, IndexSizeType, TriInd, TriInd, Index>\n'
                         '        TriangulatePseudoPolygonTask;',
                   '    struct TriangulatePseudoPolygonTask {\n'
                   '        IndexSizeType first, last;\n'
                   '        TriInd triangle, parent;\n'
                   '        Index parentSide;\n'
                   '    };')
    text = replace(text, '    std::vector<TriangulatePseudoPolygonTask> tppIterations;\n    EdgeVec remaining;',
                   '    if(m_intersectingEdgesStrategy != IntersectingConstraintEdges::TryResolve)\n'
                   '        throw std::logic_error("cap arena requires TryResolve");\n'
                   '    cdt_arena_rows<TriangulatePseudoPolygonTask> tppIterations{vertices.arena};\n'
                   '    cdt_arena_rows<Edge> remaining{vertices.arena};')
    # Raw caps always take the first, automatic bulk-insertion path. Do not
    # compile later randomized batches (which own an index vector) into it.
    text = replace(text, '    const bool isFirstTime = vertices.empty();',
                   '    const bool isFirstTime = vertices.empty();\n'
                   '    if(!isFirstTime || m_vertexInsertionOrder != VertexInsertionOrder::Auto)\n'
                   '    { m_capStatus = DEPS_ERROR; return; }')
    start = text.index('    switch(m_vertexInsertionOrder)')
    end = text.index('\n    // make sure pre-allocation was correct', start)
    text = text[:start] + ('    insertVertices_KDTreeBFS(nExistingVerts, box);\n'
                           '    if(m_capStatus != DEPS_OK) return;\n') + text[end:]
    text = replace(text, '        insertEdge(edge, edge, remaining, tppIterations);',
                   '        insertEdge(edge, edge, remaining, tppIterations);\n'
                   '        if(m_capStatus != DEPS_OK) return;')
    text = replace(text, 'std::stack<TriInd>& triStack', 'cdt_flip_stack& triStack')
    text = replace(text, '    std::stack<TriInd> insertVertexInsideTriangle(VertInd v, TriInd iT);',
                   '    void insertVertexInsideTriangle(VertInd v, TriInd iT, cdt_flip_stack& newTriangles);')
    text = replace(text, '    std::stack<TriInd> insertVertexOnEdge(VertInd v, TriInd iT1, TriInd iT2);',
                   '    void insertVertexOnEdge(VertInd v, TriInd iT1, TriInd iT2, cdt_flip_stack& newTriangles);')
    text = replace(text, '        throw FinalizedError(CDT_SOURCE_LOCATION);', '        std::abort();', 3)
    text = replace(text, '        throw std::logic_error("cap arena requires TryResolve");',
                   '        { m_capStatus = DEPS_ERROR; return; }')
    text = replace(text, '    for(TVertexIter it = first; it != last; ++it)\n'
                         '        addNewVertex(V2d<T>(getX(*it), getY(*it)), noNeighbor);',
                   '    for(TVertexIter it = first; it != last; ++it)\n    {\n'
                   '        addNewVertex(V2d<T>(getX(*it), getY(*it)), noNeighbor);\n'
                   '        if(m_capStatus != DEPS_OK) return;\n    }')
    for code in ('addSuperTriangle(box);', 'tryInitNearestPointLocator();'):
        text = check_call(text, code, count=2 if code.startswith('tryInit') else 1)
    return check_allocations(text, ['triangles.reserve(capacityTriangles)', 'vertices.reserve(capacityVertices)',
                                    'm_vertTris.reserve(capacityVertices)'])


def cavity_signatures(text):
    text = replace(text, 'const std::vector<VertInd>& poly', 'const cdt_arena_rows<VertInd>& poly', 3)
    text = replace(text, 'std::vector<TriInd>& trianglesToReuse', 'cdt_arena_rows<TriInd>& trianglesToReuse', 2)
    return replace(text, 'unordered_map<Edge, TriInd>& outerTris', 'cdt_arena_edges<Edge>& outerTris', 2)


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
    return storage_status(decline_status(bulk_queue(cap_only_metadata(text))))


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
                   '    if(fixedEdges.insert(edge) < 0) m_capStatus = DEPS_OUT_OF_MEMORY;')
    for lhs, rhs in [('Edge(iA, iVL)', 'iA, iVL'), ('Edge(iA, iVR)', 'iA, iVR'),
                     ('Edge(polyL.back(), iB)', 'polyL.back(), iB'), ('Edge(polyR.back(), iB)', 'polyR.back(), iB')]:
        text = replace(text, f'    outerTris[{lhs}] = edgeNeighbor(t, {rhs});',
                       f'    if(!outerTris.assign({lhs}, edgeNeighbor(t, {rhs})))\n'
                       '    { m_capStatus = DEPS_OUT_OF_MEMORY; return; }')
    text = replace(text, '            if(!outerTris.insert(e, outer))\n'
                         '                outerTris.at(e) = noNeighbor; // hanging edge detected',
                   '            const int inserted = outerTris.insert(e, outer);\n'
                   '            if(inserted < 0) { m_capStatus = DEPS_OUT_OF_MEMORY; return; }\n'
                   '            if(!inserted) *outerTris.find(e) = noNeighbor; // hanging edge detected', 2)
    text = replace(text, '        const TriInd outerTri = outerTris.at(outerEdge);',
                   '        auto* const outer = outerTris.find(outerEdge);\n'
                   '        if(!outer) { m_capStatus = DEPS_ERROR; return; }\n'
                   '        const TriInd outerTri = *outer;', 2)
    text = replace(text, '            outerTris.at(outerEdge) = iT;', '            *outer = iT;', 2)
    for side, tri, other in [('L', 'iTL', 'iTR'), ('R', 'iTR', 'iTL')]:
        text = check_call(text, f'poly{side}, outerTris, {tri}, {other}, intersected, tppIterations);', continuation=True)
    text = check_call(text, 'poly, outerTris, trianglesToReuse, iterations);', continuation=True)
    text = replace(text, '    for(VertInd i = 0; i < vertexCount; ++i) ii.push_back(superGeomVertCount + i);',
                   '    for(VertInd i = 0; i < vertexCount; ++i)\n'
                   '        if(!ii.push_back(superGeomVertCount + i)) { m_capStatus = DEPS_OUT_OF_MEMORY; return; }')
    text = replace(text, '    cdt_arena_queue<Task> queue(arena, detail::maxQueueLengthBFSKDTree(vertexCount));',
                   '    cdt_arena_queue<Task> queue{{&arena}, {detail::maxQueueLengthBFSKDTree(vertexCount), 0, 0, 0}};\n'
                   '    if(!queue.rows.reserve(queue.ring.capacity)) { m_capStatus = DEPS_OUT_OF_MEMORY; return; }')
    return check_allocations(text, [
        'm_vertTris.push_back(iT)', 'remaining.push_back(Edge(iVL, iB))', 'intersected.push_back(iT)',
        'polyL.reserve(2)', 'polyR.reserve(2)', 'polyL.push_back(iA)', 'polyL.push_back(iVL)',
        'polyR.push_back(iA)', 'polyR.push_back(iVR)', 'remaining.push_back(Edge(iA, iNewVert))',
        'remaining.push_back(Edge(iNewVert, iB))', 'polyL.push_back(iVopo)', 'polyR.push_back(iVopo)',
        'intersected.push_back(iTopo)', 'polyL.push_back(iB)', 'polyR.push_back(iB)',
        'remaining.push_back(Edge(iB, edge.v2()))', 'remaining.push_back(edge)',
        'iterations.push_back({0, static_cast<IndexSizeType>(poly.size() - 1), iT, iN, Index(0)})',
        'iterations.push_back({iC, iB, iNext, iT, Index(1)})', 'iterations.push_back({iA, iC, iNext, iT, Index(2)})',
        'ii.reserve(vertexCount)', 'queue.push({ii.begin(), ii.end(), box.min, box.max, VertInd(0)})',
        'queue.push({first, midIt, box.min, newBoxMax, mid})', 'queue.push({midIt + 1, last, newBoxMin, box.max, mid})',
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
    for call in ('insertVertex(*first, parent);', 'insertVertex(mid, parent);',
                 'insertVertex(iV);', 'insertVertex(*it);', 'insertVertex(iVert, walkStart);'):
        text = replace(text, f'{call}\n', f'{call}\n        if(m_capStatus != DEPS_OK) return;\n')
    text = replace(text, '            insertVertex(*first, parent);\n        if(m_capStatus != DEPS_OK) return;',
                   '            insertVertex(*first, parent);\n            if(m_capStatus != DEPS_OK) return;')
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


def bulk_queue(text):
    start = text.index('template <typename T>\nclass FixedCapacityQueue')
    end = text.index('template <typename T>\nclass less_than_x', start)
    text = text[:start] + text[end:]
    text = replace(text, '    std::vector<VertInd> ii(vertexCount);\n'
                         '    detail::iota(ii.begin(), ii.end(), superGeomVertCount);\n\n'
                         '    typedef std::vector<VertInd>::iterator It;\n'
                         '    detail::FixedCapacityQueue<tuple<It, It, V2d<T>, V2d<T>, VertInd> > queue(\n'
                         '        detail::maxQueueLengthBFSKDTree(vertexCount));\n'
                         '    queue.push(make_tuple(ii.begin(), ii.end(), box.min, box.max, VertInd(0)));\n\n'
                         '    It first, last;\n'
                         '    V2d<T> newBoxMin, newBoxMax;\n'
                         '    VertInd parent, mid;',
                   '    auto& arena = *vertices.arena;\n'
                   '    const size_t mark = arena.used;\n'
                   '    cdt_arena_rows<VertInd> ii{&arena};\n'
                   '    ii.reserve(vertexCount);\n'
                   '    for(VertInd i = 0; i < vertexCount; ++i) ii.push_back(superGeomVertCount + i);\n\n'
                   '    using It = VertInd*;\n'
                   '    struct Task { It first, last; V2d<T> min, max; VertInd parent; };\n'
                   '    cdt_arena_queue<Task> queue(arena, detail::maxQueueLengthBFSKDTree(vertexCount));\n'
                   '    const size_t reservedEnd = arena.used;\n'
                   '    queue.push({ii.begin(), ii.end(), box.min, box.max, VertInd(0)});\n\n'
                   '    V2d<T> newBoxMin, newBoxMax;\n'
                   '    VertInd mid;')
    text = replace(text, '        tie(first, last, box.min, box.max, parent) = queue.front();\n        queue.pop();',
                   '        const auto task = queue.pop();\n'
                   '        const It first = task.first, last = task.last;\n'
                   '        const VertInd parent = task.parent;\n'
                   '        box.min = task.min;\n'
                   '        box.max = task.max;')
    text = replace(text, '            queue.push(make_tuple(first, midIt, box.min, newBoxMax, mid));',
                   '            queue.push({first, midIt, box.min, newBoxMax, mid});')
    return replace(text, '            queue.push(make_tuple(midIt + 1, last, newBoxMin, box.max, mid));\n        }\n    }',
                   '            queue.push({midIt + 1, last, newBoxMin, box.max, mid});\n        }\n    }\n'
                   '    // Reclaim bulk order/queue only if no live storage followed them.\n'
                   '    if(arena.used == reservedEnd) arena.used = mark;')


def locator(text):
    text = replace(text, 'const std::vector<V2d<TCoordType> >& points',
                   'const cdt_arena_rows<V2d<TCoordType> >& points', 3)
    text = replace(text, 'typename std::vector<V2d_t>::const_iterator Cit',
                   'typename cdt_arena_rows<V2d_t>::const_iterator Cit')
    text = replace(text, '        m_kdTree = KDTree_t(min, max);',
                   '        m_kdTree = KDTree_t(min, max, *points.arena);')
    for name in ('initialize', 'addPoint'):
        text = replace(text, f'    void {name}(', f'    bool {name}(')
    text = replace(text, '            m_kdTree.insert(i, points);\n        }\n    }',
                   '            if(!m_kdTree.insert(i, points)) return false;\n        }\n        return true;\n    }')
    text = replace(text, '        m_kdTree.insert(i, points);', '        return m_kdTree.insert(i, points);')
    return replace(text, '        return m_kdTree.nearest(pos, points).second;',
                   '        typename KDTree_t::value_type result;\n'
                   '        return m_kdTree.nearest(pos, points, result) ? result.second : noVertex;')


def kd_tree(text):
    # Change node and stack storage, not walk order, splits, or tie handling.
    text = replace(text, '#include "CDTUtils.h"', '#include "CDTUtils.h"\n#include "cdt_arena_rows.h"')
    text = replace(text, 'const std::vector<point_type>& points',
                   'const cdt_arena_rows<point_type>& points', 3)
    text = replace(text, '    typedef std::vector<point_index> point_data_vec;',
                   '    struct LeafIds {\n'
                   '        static_assert(NumVerticesInLeaf > 0);\n'
                   '        point_index ids[NumVerticesInLeaf]{};\n'
                   '        size_t count = 0;\n'
                   '        using const_iterator = const point_index*;\n'
                   '        size_t size() const { return count; }\n'
                   '        point_index front() const { return ids[0]; }\n'
                   '        const_iterator begin() const { return ids; }\n'
                   '        const_iterator end() const { return ids + count; }\n'
                   '        void push_back(point_index id) {\n'
                   '            if(count == NumVerticesInLeaf) std::abort(); // Split moves at most one leaf.\n'
                   '            ids[count++] = id;\n'
                   '        }\n'
                   '    };')
    text = replace(text, 'point_data_vec', 'LeafIds', 7)
    text = replace(text, '#include <limits>', '#include <limits>\n#include <cstdlib>')
    text = replace(text, '            data.reserve(NumVerticesInLeaf);\n', '')
    text = replace(text, '                n.data = LeafIds();\n', '')
    start = text.index('    /// Default constructor\n    KDTree()')
    end = text.index('    CDT::VertInd size() const', start)
    text = text[:start] + '''    // No root or stack until the cap initializes its locator.
    KDTree() = default;

    KDTree(const point_type& min, const point_type& max, cdt_cap_scratch& arena)
        : m_nodes{&arena}, m_min(min), m_max(max), m_isRootBoxInitialized(true), m_tasksStack{&arena}
    {}

''' + text[end:]
    text = replace(text, '    node_index m_root;\n    std::vector<Node> m_nodes;\n'
                         '    NodeSplitDirection::Enum m_rootDir;\n    point_type m_min;\n'
                         '    point_type m_max;\n    CDT::VertInd m_size;\n\n    bool m_isRootBoxInitialized;',
                   '    node_index m_root = 0;\n    cdt_arena_rows<Node> m_nodes;\n'
                   '    NodeSplitDirection::Enum m_rootDir = NodeSplitDirection::X;\n'
                   '    point_type m_min{0, 0}, m_max{0, 0};\n'
                   '    CDT::VertInd m_size = 0;\n    bool m_isRootBoxInitialized = false;')
    text = replace(text, '        const node_index newNodeIndex = static_cast<node_index>(m_nodes.size());',
                   '        if(m_nodes.size() == CDT::noVertex) return CDT::noVertex;\n'
                   '        const node_index newNodeIndex = static_cast<node_index>(m_nodes.size());')
    text = replace(text, '        m_nodes.push_back(Node());\n        return newNodeIndex;',
                   '        return m_nodes.push_back(Node()) ? newNodeIndex : CDT::noVertex;')
    text = replace(text, '    void\n    insert(', '    bool\n    insert(')
    text = replace(text, '        ++m_size;',
                   '        if(m_nodes.empty() && addNewNode() == CDT::noVertex) return false;\n        ++m_size;')
    text = replace(text, '            extendTree(pos);', '            if(!extendTree(pos)) return false;')
    text = replace(text, '                    pd.push_back(iPoint);\n                    return;',
                   '                    pd.push_back(iPoint);\n                    return true;')
    text = replace(text, '                const node_index c1 = addNewNode(), c2 = addNewNode();',
                   '                const node_index c1 = addNewNode();\n'
                   '                if(c1 == CDT::noVertex) return false;\n'
                   '                const node_index c2 = addNewNode();\n'
                   '                if(c2 == CDT::noVertex) return false;')
    text = replace(text, '    void extendTree(', '    bool extendTree(')
    text = replace(text, '        const node_index newRoot = addNewNode();\n        const node_index newLeaf = addNewNode();',
                   '        const node_index newRoot = addNewNode();\n'
                   '        if(newRoot == CDT::noVertex) return false;\n'
                   '        const node_index newLeaf = addNewNode();\n'
                   '        if(newLeaf == CDT::noVertex) return false;')
    text = replace(text, '        m_root = newRoot;', '        m_root = newRoot;\n        return true;')
    text = replace(text, '    value_type nearest(\n        const point_type& point,\n'
                         '        const cdt_arena_rows<point_type>& points) const\n    {\n        value_type out;',
                   '    bool nearest(\n        const point_type& point,\n'
                   '        const cdt_arena_rows<point_type>& points, value_type& out) const\n    {\n'
                   '        m_tasksStack.clear();\n        out.second = CDT::noVertex;')
    text = replace(text, '        return out;', '        return true;')
    text = replace(text, '    mutable std::vector<NearestTask> m_tasksStack;',
                   '    mutable cdt_arena_rows<NearestTask> m_tasksStack;')
    text = replace(text, '        int iTask = -1;\n'
                         '        coord_type minDistSq = std::numeric_limits<coord_type>::max();\n'
                         '        m_tasksStack[++iTask] =\n'
                         '            NearestTask(m_root, m_min, m_max, m_rootDir, minDistSq);\n'
                         '        while(iTask != -1)\n'
                         '        {\n'
                         '            const NearestTask t = m_tasksStack[iTask--];',
                   '        if(!m_tasksStack.reserve(InitialStackDepth)) return false;\n'
                   '        coord_type minDistSq = std::numeric_limits<coord_type>::max();\n'
                   '        if(!m_tasksStack.push_back(NearestTask(m_root, m_min, m_max, m_rootDir, minDistSq))) return false;\n'
                   '        while(!m_tasksStack.empty())\n'
                   '        {\n'
                   '            const NearestTask t = m_tasksStack.back();\n'
                   '            m_tasksStack.pop_back();')
    text = replace(text, '                if(iTask + 2 >= static_cast<int>(m_tasksStack.size()))\n'
                         '                {\n                    m_tasksStack.resize(\n'
                         '                        m_tasksStack.size() + StackDepthIncrement);\n                }\n', '')
    for child, low, high in [(1, 'newMin', 't.max'), (0, 't.min', 'newMax')]:
        old = f'm_tasksStack[++iTask] = NearestTask(\n                        n.children[{child}], {low}, {high}, newDir, toMidSq);'
        text = replace(text, old, f'if(!m_tasksStack.push_back(NearestTask(\n'
                                  f'                        n.children[{child}], {low}, {high}, newDir, toMidSq))) return false;', 2)
    return text


def utils(text):
    # These asserted helpers only accept local triangle slots 0..2. They
    # are not input-decline sites; keep broken invariants fatal in release.
    text = replace(text, '#include "CDTUtils.h"', '#include "CDTUtils.h"\n#include <cstdlib>')
    for name in ('vertex', 'neighbor'):
        text = replace(text, f'throw std::runtime_error("Invalid {name} index");', 'std::abort();')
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
        for name, transform in [('Triangulation.h', header), ('Triangulation.hpp', implementation),
                                ('LocatorKDTree.h', locator), ('KDTree.h', kd_tree),
                                ('CDTUtils.h', None), ('CDTUtils.hpp', utils)]:
            text = (CDT / 'CDT/include' / name).read_text(encoding='utf-8')
            results[name] = transform(text) if transform else text
        out.mkdir(parents=True)
        for name, text in results.items():
            (out / name).write_text(text, encoding='utf-8', newline='\n')
    except (OSError, ValueError, subprocess.CalledProcessError) as error:
        parser.exit(1, f'CDT overlay: {error}\n')


if __name__ == '__main__':
    main()
