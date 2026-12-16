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
                   '#include "cdt_flip_stack.h"\n#include "deps.h"')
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


def locator(text):
    # First bulk insertion walks from BFS parents. TryResolve splits on a
    # known triangle edge, then follows adjacency. Neither queries a locator.
    # ponytail: keep the template shape until the cap no longer uses CDT headers.
    notice = text.split('\n\n', 1)[0]
    return notice + '''

#ifndef CDT_POINTKDTREE_H
#define CDT_POINTKDTREE_H
#include "CDTUtils.h"
#include "cdt_arena_rows.h"
#include <cstdlib>
namespace CDT {
template<class T> struct LocatorKDTree {
    bool initialized = false;
    bool initialize(const cdt_arena_rows<V2d<T>> &) { initialized = true; return true; }
    bool addPoint(VertInd, const cdt_arena_rows<V2d<T>> &) { return true; }
    bool empty() const { return !initialized; }
    VertInd nearPoint(const V2d<T> &, const cdt_arena_rows<V2d<T>> &) const { std::abort(); }
};
}
#endif
'''


def utils(text):
    # These asserted helpers only accept local triangle slots 0..2. They
    # are not input-decline sites; keep broken invariants fatal in release.
    text = replace(text, '#include "predicates.h" // robust predicates: orient, in-circle',
                   '#include "cdt_predicates.h"\n#include <cstdlib>\n#include <type_traits>')
    text = replace(text, '    return predicates::adaptive::orient2d(v1.x, v1.y, v2.x, v2.y, p.x, p.y);',
                   '    static_assert(std::is_same_v<T, double>);\n'
                   '    return cdt_orient2d(v1.x, v1.y, v2.x, v2.y, p.x, p.y);')
    text = replace(text, '    return incircle(v1.x, v1.y, v2.x, v2.y, v3.x, v3.y, p.x, p.y) > T(0);',
                   '    static_assert(std::is_same_v<T, double>);\n'
                   '    return cdt_incircle(v1.x, v1.y, v2.x, v2.y, v3.x, v3.y, p.x, p.y) > T(0);')
    text = replace(text, '    using namespace predicates::adaptive;\n', '', 2)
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
                                ('LocatorKDTree.h', locator), ('CDTUtils.h', None), ('CDTUtils.hpp', utils)]:
            text = (CDT / 'CDT/include' / name).read_text(encoding='utf-8')
            results[name] = transform(text) if transform else text
        out.mkdir(parents=True)
        for name, text in results.items():
            (out / name).write_text(text, encoding='utf-8', newline='\n')
    except (OSError, ValueError, subprocess.CalledProcessError) as error:
        parser.exit(1, f'CDT overlay: {error}\n')


if __name__ == '__main__':
    main()
