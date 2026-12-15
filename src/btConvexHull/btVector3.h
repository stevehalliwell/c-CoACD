/*
Copyright (c) 2003-2006 Gino van den Bergen / Erwin Coumans  http://continuousphysics.com/Bullet/

This software is provided 'as-is', without any express or implied warranty.
In no event will the authors be held liable for any damages arising from the use of this software.
Permission is granted to anyone to use this software for any purpose, 
including commercial applications, and to alter it and redistribute it freely, 
subject to the following restrictions:

1. The origin of this software must not be misrepresented; you must not claim that you wrote the original software. If you use this software in a product, an acknowledgment in the product documentation would be appreciated but is not required.
2. Altered source versions must be plainly marked as such, and must not be misrepresented as being the original software.
3. This notice may not be removed or altered from any source distribution.
*/

#ifndef BT_VECTOR3_H
#define BT_VECTOR3_H

// CoACD subset of Bullet's vector operations for unshrunk hulls.
#include "btMinMax.h"
#include "btScalar.h"


/**@brief btVector3 can be used to represent 3D points and vectors.
 * It has an un-used w component to suit 16-byte alignment when btVector3 is stored in containers. This extra component can be used by derived classes (Quaternion?) or by user
 * Ideally, this class should be replaced by a platform optimized SIMD version that keeps the data in registers
 */
ATTRIBUTE_ALIGNED16(class)
btVector3
{
public:
#if defined(__SPU__) && defined(__CELLOS_LV2__)
    btScalar m_floats[4];

public:
    SIMD_FORCE_INLINE const vec_float4& get128() const
    {
        return *((const vec_float4*)&m_floats[0]);
    }

public:
#else //__CELLOS_LV2__ __SPU__
#ifdef BT_USE_SSE // _WIN32
    union {
        __m128 mVec128;
        btScalar m_floats[4];
    };
    SIMD_FORCE_INLINE __m128 get128() const
    {
        return mVec128;
    }
    SIMD_FORCE_INLINE void set128(__m128 v128)
    {
        mVec128 = v128;
    }
#else
    btScalar m_floats[4];
#endif
#endif //__CELLOS_LV2__ __SPU__

public:
    /**@brief No initialization constructor */
    SIMD_FORCE_INLINE btVector3() {}

    /**@brief Constructor from scalars 
   * @param x X value
   * @param y Y value 
   * @param z Z value 
   */
    SIMD_FORCE_INLINE btVector3(const btScalar& x, const btScalar& y, const btScalar& z)
    {
        m_floats[0] = x;
        m_floats[1] = y;
        m_floats[2] = z;
        m_floats[3] = btScalar(0.);
    }

    /**@brief Scale the vector
   * @param s Scale factor */
    SIMD_FORCE_INLINE btVector3& operator*=(const btScalar& s)
    {
        m_floats[0] *= s;
        m_floats[1] *= s;
        m_floats[2] *= s;
        return *this;
    }

    /**@brief Inversely scale the vector 
   * @param s Scale factor to divide by */
    SIMD_FORCE_INLINE btVector3& operator/=(const btScalar& s)
    {
        btFullAssert(s != btScalar(0.0));
        return * this *= btScalar(1.0) / s;
    }

    /**@brief Return the axis with the smallest value 
   * Note return values are 0,1,2 for x, y, or z */
    SIMD_FORCE_INLINE int32_t minAxis() const
    {
        return m_floats[0] < m_floats[1] ? (m_floats[0] < m_floats[2] ? 0 : 2) : (m_floats[1] < m_floats[2] ? 1 : 2);
    }

    /**@brief Return the axis with the largest value 
   * Note return values are 0,1,2 for x, y, or z */
    SIMD_FORCE_INLINE int32_t maxAxis() const
    {
        return m_floats[0] < m_floats[1] ? (m_floats[1] < m_floats[2] ? 2 : 1) : (m_floats[0] < m_floats[2] ? 2 : 0);
    }

    /**@brief Return the x value */
    SIMD_FORCE_INLINE const btScalar& getX() const { return m_floats[0]; }
    /**@brief Return the y value */
    SIMD_FORCE_INLINE const btScalar& getY() const { return m_floats[1]; }
    /**@brief Return the z value */
    SIMD_FORCE_INLINE const btScalar& getZ() const { return m_floats[2]; }
    SIMD_FORCE_INLINE const btScalar& x() const { return m_floats[0]; }
    /**@brief Return the y value */
    SIMD_FORCE_INLINE const btScalar& y() const { return m_floats[1]; }
    /**@brief Return the z value */
    SIMD_FORCE_INLINE const btScalar& z() const { return m_floats[2]; }
    /**@brief Return the w value */
    SIMD_FORCE_INLINE const btScalar& w() const { return m_floats[3]; }

    SIMD_FORCE_INLINE operator btScalar*() { return &m_floats[0]; }
    SIMD_FORCE_INLINE operator const btScalar*() const { return &m_floats[0]; }

    /**@brief Set each element to the max of the current values and the values of another btVector3
   * @param other The other btVector3 to compare with 
   */
    SIMD_FORCE_INLINE void setMax(const btVector3& other)
    {
        btSetMax(m_floats[0], other.m_floats[0]);
        btSetMax(m_floats[1], other.m_floats[1]);
        btSetMax(m_floats[2], other.m_floats[2]);
        btSetMax(m_floats[3], other.w());
    }
    /**@brief Set each element to the min of the current values and the values of another btVector3
   * @param other The other btVector3 to compare with 
   */
    SIMD_FORCE_INLINE void setMin(const btVector3& other)
    {
        btSetMin(m_floats[0], other.m_floats[0]);
        btSetMin(m_floats[1], other.m_floats[1]);
        btSetMin(m_floats[2], other.m_floats[2]);
        btSetMin(m_floats[3], other.w());
    }
};

/**@brief Return the sum of two vectors (Point symantics)*/
SIMD_FORCE_INLINE btVector3
operator+(const btVector3& v1, const btVector3& v2)
{
    return btVector3(v1.m_floats[0] + v2.m_floats[0], v1.m_floats[1] + v2.m_floats[1], v1.m_floats[2] + v2.m_floats[2]);
}

/**@brief Return the elementwise product of two vectors */
SIMD_FORCE_INLINE btVector3
operator*(const btVector3& v1, const btVector3& v2)
{
    return btVector3(v1.m_floats[0] * v2.m_floats[0], v1.m_floats[1] * v2.m_floats[1], v1.m_floats[2] * v2.m_floats[2]);
}

/**@brief Return the difference between two vectors */
SIMD_FORCE_INLINE btVector3
operator-(const btVector3& v1, const btVector3& v2)
{
    return btVector3(v1.m_floats[0] - v2.m_floats[0], v1.m_floats[1] - v2.m_floats[1], v1.m_floats[2] - v2.m_floats[2]);
}
/**@brief Return the vector scaled by s */
SIMD_FORCE_INLINE btVector3
operator*(const btVector3& v, const btScalar& s)
{
    return btVector3(v.m_floats[0] * s, v.m_floats[1] * s, v.m_floats[2] * s);
}

#endif //BT_VECTOR3_H
