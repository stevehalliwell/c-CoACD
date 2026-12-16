#pragma once

#include "cdt_arena_rows.h"
#include "cdt_ring.h"

#include <cstdlib>

template<class T> struct cdt_arena_queue {
    cdt_arena_rows<T> rows;
    cdt_ring ring;

    bool empty() const { return !ring.count; }
    [[nodiscard]] bool push(const T &value)
    {
        size_t slot;
        if (!cdt_ring_push(&ring, &slot)) return false;
        std::construct_at(rows.items + slot, value);
        return true;
    }
    T pop()
    {
        size_t slot;
        if (!cdt_ring_pop(&ring, &slot)) std::abort(); // Caller established !empty().
        return rows.items[slot];
    }
};
