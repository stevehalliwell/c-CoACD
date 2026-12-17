#ifndef COACD_TRIANGLE_INTERSECTION_H
#define COACD_TRIANGLE_INTERSECTION_H

#ifdef __cplusplus
extern "C" {
#endif

typedef enum triangle_intersection_result {
    TRIANGLE_SEPARATE,
    TRIANGLE_INTERSECTS,
    TRIANGLE_NO_NORMALS,
    TRIANGLE_UNRESOLVED_COPLANAR
} triangle_intersection_result;

/* Six borrowed float points. Caller excludes shared points; no intersection
   endpoints are returned. The final two statuses preserve legacy errors. */
triangle_intersection_result triangle_intersects(const float v0[3], const float v1[3], const float v2[3],
                                                 const float u0[3], const float u1[3], const float u2[3]);

#ifdef __cplusplus
}
#endif

#endif
