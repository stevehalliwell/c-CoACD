/*
Copyright (c) 2011 Ole Kniemeyer, MAXON, www.maxon.net

This software is provided 'as-is', without any express or implied warranty.
In no event will the authors be held liable for any damages arising from the use of this software.
Permission is granted to anyone to use this software for any purpose, 
including commercial applications, and to alter it and redistribute it freely, 
subject to the following restrictions:

1. The origin of this software must not be misrepresented; you must not claim that you wrote the original software. If you use this software in a product, an acknowledgment in the product documentation would be appreciated but is not required.
2. Altered source versions must be plainly marked as such, and must not be misrepresented as being the original software.
3. This notice may not be removed or altered from any source distribution.
*/

#ifndef BT_CONVEX_HULL_COMPUTER_H
#define BT_CONVEX_HULL_COMPUTER_H

// CoACD adaptation of Bullet's hull computer; not the general Bullet API.
#include "btAlignedObjectArray.h"
#include "btVector3.h"
#include <vector>
#include <array>

using namespace std;

/// Convex hull implementation based on Preparata and Hong
/// See http://code.google.com/p/bullet/issues/detail?id=275
/// Ole Kniemeyer, MAXON Computer GmbH
class btConvexHullComputer {
// private:
//     btScalar compute(vector<array<double, 3>> points);

public:
    class Edge {
    private:
        int32_t next;
        int32_t reverse;
        int32_t targetVertex;

        friend class btConvexHullComputer;

    public:
        int32_t getSourceVertex() const
        {
            return (this + reverse)->targetVertex;
        }

        int32_t getTargetVertex() const
        {
            return targetVertex;
        }

        const Edge* getNextEdgeOfVertex() const // clockwise list of all edges of a vertex
        {
            return this + next;
        }

        const Edge* getNextEdgeOfFace() const // counter-clockwise list of all edges of a face
        {
            return (this + reverse)->getNextEdgeOfVertex();
        }

        const Edge* getReverseEdge() const
        {
            return this + reverse;
        }
    };

    // Vertices of the output hull
    btAlignedObjectArray<btVector3> vertices;

    // Edges of the output hull
    btAlignedObjectArray<Edge> edges;

    // Faces of the convex hull. Each entry is an index into the "edges" array pointing to an edge of the face. Faces are planar n-gons
    btAlignedObjectArray<int32_t> faces;

    // CoACD uses the unshrunk hull. Borrow points; replace vertices, edges and faces.
    void compute(const vector<array<double, 3>>& points);
};

#endif //BT_CONVEX_HULL_COMPUTER_H
