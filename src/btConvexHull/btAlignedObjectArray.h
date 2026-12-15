/*
Bullet Continuous Collision Detection and Physics Library
Copyright (c) 2003-2006 Erwin Coumans  http://continuousphysics.com/Bullet/

This software is provided 'as-is', without any express or implied warranty.
In no event will the authors be held liable for any damages arising from the use of this software.
Permission is granted to anyone to use this software for any purpose, 
including commercial applications, and to alter it and redistribute it freely, 
subject to the following restrictions:

1. The origin of this software must not be misrepresented; you must not claim that you wrote the original software. If you use this software in a product, an acknowledgment in the product documentation would be appreciated but is not required.
2. Altered source versions must be plainly marked as such, and must not be misrepresented as being the original software.
3. This notice may not be removed or altered from any source distribution.
*/

#ifndef BT_OBJECT_ARRAY__
#define BT_OBJECT_ARRAY__

#include "btAlignedAllocator.h"
#include "btScalar.h" // has definitions like SIMD_FORCE_INLINE

///If the platform doesn't support placement new, you can disable BT_USE_PLACEMENT_NEW
///then the btAlignedObjectArray doesn't support objects with virtual methods, and non-trivial constructors/destructors
///You can enable BT_USE_MEMCPY, then swapping elements in the array will use memcpy instead of operator=
///see discussion here: http://continuousphysics.com/Bullet/phpBB2/viewtopic.php?t=1231 and
///http://www.continuousphysics.com/Bullet/phpBB2/viewtopic.php?t=1240

#define BT_USE_PLACEMENT_NEW 1
//#define BT_USE_MEMCPY 1 //disable, because it is cumbersome to find out for each platform where memcpy is defined. It can be in <memory.h> or <string.h> or otherwise...

#ifdef BT_USE_MEMCPY
#include <memory.h>
#include <string.h>
#endif //BT_USE_MEMCPY

#ifdef BT_USE_PLACEMENT_NEW
#include <new> //for placement new
#endif //BT_USE_PLACEMENT_NEW

///The btAlignedObjectArray template class uses a subset of the stl::vector interface for its methods
///It is developed to replace stl::vector to avoid portability issues, including STL alignment issues to add SIMD/SSE data
template <typename T>
//template <class T>
class btAlignedObjectArray {
    int32_t m_size;
    int32_t m_capacity;
    T* m_data;

protected:
    SIMD_FORCE_INLINE int32_t allocSize(int32_t size)
    {
        return (size ? size * 2 : 1);
    }
    SIMD_FORCE_INLINE void copy(int32_t start, int32_t end, T* dest) const
    {
        int32_t i;
        for (i = start; i < end; ++i)
#ifdef BT_USE_PLACEMENT_NEW
            new (&dest[i]) T(m_data[i]);
#else
            dest[i] = m_data[i];
#endif //BT_USE_PLACEMENT_NEW
    }

    SIMD_FORCE_INLINE void init()
    {
        m_data = 0;
        m_size = 0;
        m_capacity = 0;
    }
    SIMD_FORCE_INLINE void destroy(int32_t first, int32_t last)
    {
        int32_t i;
        for (i = first; i < last; i++) {
            m_data[i].~T();
        }
    }

    SIMD_FORCE_INLINE void* allocate(int32_t size)
    {
        if (size)
            return btAlignedAlloc(sizeof(T) * size, 16);
        return 0;
    }

    SIMD_FORCE_INLINE void deallocate()
    {
        if (m_data) {
            btAlignedFree(m_data);
            m_data = 0;
        }
    }

public:
    // CoACD subset: storage is always owned; arrays cannot be copied.
    btAlignedObjectArray(const btAlignedObjectArray&) = delete;
    btAlignedObjectArray& operator=(const btAlignedObjectArray&) = delete;

    btAlignedObjectArray()
    {
        init();
    }

    ~btAlignedObjectArray()
    {
        clear();
    }

    /// return the number of elements in the array
    SIMD_FORCE_INLINE int32_t size() const
    {
        return m_size;
    }

    SIMD_FORCE_INLINE const T& operator[](int32_t n) const
    {
        btAssert(n >= 0);
        btAssert(n < size());
        return m_data[n];
    }

    SIMD_FORCE_INLINE T& operator[](int32_t n)
    {
        btAssert(n >= 0);
        btAssert(n < size());
        return m_data[n];
    }

    ///clear the array, deallocated memory. Generally it is better to use array.resize(0), to reduce performance overhead of run-time memory (de)allocations.
    SIMD_FORCE_INLINE void clear()
    {
        destroy(0, size());

        deallocate();

        init();
    }

    ///resize changes the number of elements in the array. If the new size is larger, the new elements will be constructed using the optional second argument.
    ///when the new number of elements is smaller, the destructor will be called, but memory will not be freed, to reduce performance overhead of run-time memory (de)allocations.
    SIMD_FORCE_INLINE void resize(int32_t newsize, const T& fillData = T())
    {
        int32_t curSize = size();

        if (newsize < curSize) {
            for (int32_t i = newsize; i < curSize; i++) {
                m_data[i].~T();
            }
        }
        else {
            if (newsize > size()) {
                reserve(newsize);
            }
#ifdef BT_USE_PLACEMENT_NEW
            for (int32_t i = curSize; i < newsize; i++) {
                new (&m_data[i]) T(fillData);
            }
#endif //BT_USE_PLACEMENT_NEW
        }

        m_size = newsize;
    }

    SIMD_FORCE_INLINE void push_back(const T& _Val)
    {
        int32_t sz = size();
        if (sz == capacity()) {
            reserve(allocSize(size()));
        }

#ifdef BT_USE_PLACEMENT_NEW
        new (&m_data[m_size]) T(_Val);
#else
        m_data[size()] = _Val;
#endif //BT_USE_PLACEMENT_NEW

        m_size++;
    }

    /// return the pre-allocated (reserved) elements, this is at least as large as the total number of elements,see size() and reserve()
    SIMD_FORCE_INLINE int32_t capacity() const
    {
        return m_capacity;
    }

    SIMD_FORCE_INLINE void reserve(int32_t _Count)
    { // determine new minimum length of allocated storage
        if (capacity() < _Count) { // not enough room, reallocate
            T* s = (T*)allocate(_Count);

            copy(0, size(), s);

            destroy(0, size());

            deallocate();

            m_data = s;

            m_capacity = _Count;
        }
    }

    template <typename L>
    void quickSortInternal(const L& CompareFunc, int32_t lo, int32_t hi)
    {
        //  lo is the lower index, hi is the upper index
        //  of the region of array a that is to be sorted
        int32_t i = lo, j = hi;
        T x = m_data[(lo + hi) / 2];

        //  partition
        do {
            while (CompareFunc(m_data[i], x))
                i++;
            while (CompareFunc(x, m_data[j]))
                j--;
            if (i <= j) {
                swap(i, j);
                i++;
                j--;
            }
        } while (i <= j);

        //  recursion
        if (lo < j)
            quickSortInternal(CompareFunc, lo, j);
        if (i < hi)
            quickSortInternal(CompareFunc, i, hi);
    }

    template <typename L>
    void quickSort(const L& CompareFunc)
    {
        //don't sort 0 or 1 elements
        if (size() > 1) {
            quickSortInternal(CompareFunc, 0, size() - 1);
        }
    }

    void swap(int32_t index0, int32_t index1)
    {
#ifdef BT_USE_MEMCPY
        char temp[sizeof(T)];
        memcpy(temp, &m_data[index0], sizeof(T));
        memcpy(&m_data[index0], &m_data[index1], sizeof(T));
        memcpy(&m_data[index1], temp, sizeof(T));
#else
        T temp = m_data[index0];
        m_data[index0] = m_data[index1];
        m_data[index1] = temp;
#endif //BT_USE_PLACEMENT_NEW
    }

};

#endif //BT_OBJECT_ARRAY__
