#include "deps_hull_output.h"

#include <libqhull_r/qhull_ra.h>

#include <climits>
#include <utility>

namespace
{
    struct QhullContext {
        qhT state;

        QhullContext() { qh_zero(&state, stderr); }
        ~QhullContext()
        {
            int pieces, bytes;
            qh_freeqhull(&state, !qh_ALL);
            qh_memfreeshort(&state, &pieces, &bytes);
        }
        QhullContext(const QhullContext &) = delete;
        QhullContext &operator=(const QhullContext &) = delete;
    };
}

extern "C" deps_status deps_qhull_hull(deps_rows xyz, deps_output *points, deps_output *triangles)
{
    using namespace coacd::deps_detail;
    return status([&] {
        if (xyz.count < 4) return DEPS_NO_RESULT;
        if (xyz.count > INT_MAX / 3) return DEPS_ERROR; // Qhull multiplies the count and dimension in int.

        std::vector<coordT> packed;
        packed.reserve(3 * xyz.count);
        for (size_t i = 0; i < xyz.count; ++i)
        {
            const auto p = read<double, 3>(xyz, i);
            if (!finite(p)) return DEPS_NO_RESULT;
            packed.insert(packed.end(), p.begin(), p.end());
        }
        QhullContext context;
        qhT *qh = &context.state; // Required name for FORALLfacets.
        char options[] = "qhull Qt";
        // Qhull catches longjmp within this call. Extraction below does not call
        // allocating Qhull helpers or retain any pointers into the context.
        const int result = qh_new_qhull(qh, 3, static_cast<int>(xyz.count), packed.data(), False, options, nullptr, stderr);
        if (result == qh_ERRmem) return DEPS_OUT_OF_MEMORY;
        if (result != qh_ERRnone) return DEPS_NO_RESULT;

        IndexedHullOutput output{std::vector<int>(xyz.count, -1), *points, *triangles};
        facetT *facet;
        FORALLfacets
        {
            if (!facet->simplicial || qh_setsize(qh, facet->vertices) != 3) return DEPS_NO_RESULT;
            HullFace ids;
            std::array<HullPoint, 3> positions;
            for (int i = 0; i < 3; ++i)
            {
                const auto *vertex = SETelemt_(facet->vertices, i, vertexT);
                ids[i] = qh_pointid(qh, vertex->point);
                if (ids[i] < 0 || static_cast<size_t>(ids[i]) >= xyz.count) return DEPS_ERROR;
                positions[i] = read<double, 3>(xyz, ids[i]);
            }
            const double orientation = dot(triangle_normal(positions[0], positions[1], positions[2]),
                                           {facet->normal[0], facet->normal[1], facet->normal[2]});
            if (!std::isfinite(orientation) || orientation == 0) return DEPS_NO_RESULT;
            if (orientation < 0)
            {
                std::swap(ids[1], ids[2]);
                std::swap(positions[1], positions[2]);
            }
            output.append_face(ids, positions);
        }
        return output.next_id < 4 ? DEPS_NO_RESULT : DEPS_OK;
    });
}
