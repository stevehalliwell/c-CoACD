#pragma once

#include "cdt_edge_table.h"

template<class Edge> struct cdt_arena_edges {
    cdt_edge_table table{nullptr, nullptr, 0, 0, 1};

    // Vendor Edge already sorts the two endpoints.
    static uint64_t key(const Edge &edge) { return (uint64_t(edge.v1()) << 32) | edge.v2(); }

    bool contains(const Edge &edge) const { return cdt_edge_find(table, key(edge)) != nullptr; }
    void erase(const Edge &edge) { cdt_edge_erase(&table, key(edge)); }
    void clear() { cdt_edge_clear(&table); }
    [[nodiscard]] bool reserve(size_t count) { return cdt_edge_reserve(&table, count) != 0; }
    [[nodiscard]] int insert(const Edge &edge, uint32_t value = 0)
    {
        uint32_t *entry;
        return cdt_edge_insert(&table, key(edge), value, &entry);
    }
    [[nodiscard]] bool assign(const Edge &edge, uint32_t value)
    {
        uint32_t *entry;
        if (cdt_edge_insert(&table, key(edge), value, &entry) < 0) return false;
        *entry = value;
        return true;
    }
    uint32_t *find(const Edge &edge) const { return cdt_edge_find(table, key(edge)); }
};
