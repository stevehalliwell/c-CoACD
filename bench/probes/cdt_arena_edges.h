#pragma once

#include "cdt_edge_table.h"

#include <new>
#include <stdexcept>

template<class Edge> struct cdt_arena_edges {
    cdt_edge_table table{nullptr, nullptr, 0, 0, 1};

    // Vendor Edge already sorts the two endpoints.
    static uint64_t key(const Edge &edge) { return (uint64_t(edge.v1()) << 32) | edge.v2(); }

    bool contains(const Edge &edge) const { return cdt_edge_find(table, key(edge)) != nullptr; }
    void erase(const Edge &edge) { cdt_edge_erase(&table, key(edge)); }
    void clear() { cdt_edge_clear(&table); }
    void reserve(size_t count) { if (!cdt_edge_reserve(&table, count)) throw std::bad_alloc(); }
    bool insert(const Edge &edge, uint32_t value = 0)
    {
        uint32_t *entry;
        const int status = cdt_edge_insert(&table, key(edge), value, &entry);
        if (status < 0) throw std::bad_alloc();
        return status != 0;
    }
    uint32_t &operator[](const Edge &edge)
    {
        uint32_t *entry;
        if (cdt_edge_insert(&table, key(edge), 0, &entry) < 0) throw std::bad_alloc();
        return *entry;
    }
    uint32_t &at(const Edge &edge)
    {
        auto *entry = cdt_edge_find(table, key(edge));
        if (!entry) throw std::out_of_range("CDT cavity edge not found");
        return *entry;
    }
};
