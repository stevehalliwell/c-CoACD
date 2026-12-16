#pragma once

#include "cdt_arena_rows.h"
#include "cdt_ring.h"

#include <stdexcept>

template<class T> struct cdt_arena_queue {
    cdt_arena_rows<T> rows;
    cdt_ring ring;

    cdt_arena_queue(cdt_cap_scratch &arena, size_t capacity) : rows{&arena}, ring{capacity, 0, 0, 0}
    {
        rows.reserve(capacity);
    }
    bool empty() const { return !ring.count; }
    void push(const T &value)
    {
        size_t slot;
        if (!cdt_ring_push(&ring, &slot)) throw std::bad_alloc();
        std::construct_at(rows.items + slot, value);
    }
    T pop()
    {
        size_t slot;
        if (!cdt_ring_pop(&ring, &slot)) throw std::logic_error("CDT insertion queue is empty");
        return rows.items[slot];
    }
};
