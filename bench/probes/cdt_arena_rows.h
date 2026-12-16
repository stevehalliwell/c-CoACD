#pragma once

// Typed view for the staged CDT code. Rows have no destructor work. Reserve
// copies live rows into a new arena slice; neither view owns the backing.
#include "cdt_cap_scratch.h"

#include <algorithm>
#include <cstddef>
#include <cstdint>
#include <memory>
#include <type_traits>

template<class T> struct cdt_arena_rows {
    static_assert(std::is_nothrow_copy_constructible_v<T> && std::is_trivially_destructible_v<T>);
    static_assert(alignof(T) <= alignof(std::max_align_t));
    using const_iterator = const T *;

    cdt_cap_scratch *arena = nullptr;
    T *items = nullptr;
    size_t count = 0, capacity = 0;

    size_t size() const { return count; }
    bool empty() const { return count == 0; }
    T *begin() { return items; }
    T *end() { return count ? items + count : items; }
    const T *begin() const { return items; }
    const T *end() const { return count ? items + count : items; }
    const T &front() const { return items[0]; }
    const T &back() const { return items[count-1]; }
    T &operator[](size_t i) { return items[i]; }
    const T &operator[](size_t i) const { return items[i]; }
    void clear() { count = 0; }
    void pop_back() { --count; }

    [[nodiscard]] bool reserve(size_t n)
    {
        if (n <= capacity) return true;
        if (!arena) return false;
        auto *next = static_cast<T *>(cdt_cap_take(arena, n, sizeof(T), alignof(T)));
        if (!next) return false;
        if (count) std::uninitialized_copy_n(items, count, next);
        items = next;
        capacity = n;
        return true;
    }
    [[nodiscard]] bool push_back(const T &value)
    {
        if (count == capacity) {
            constexpr size_t limit = PTRDIFF_MAX / sizeof(T);
            if (count == limit || !reserve(count + std::min(count ? count : size_t(1), limit - count))) return false;
        }
        std::construct_at(items + count, value);
        ++count;
        return true;
    }

    // Only needed to compile CDT's unused finalization API in the overlay.
    void erase(T *first, T *last)
    {
        if (first == last) return;
        std::move(last, end(), first);
        count -= static_cast<size_t>(last-first);
    }
};
