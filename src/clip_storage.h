#pragma once

#include <algorithm>
#include <cassert>
#include <cstddef>
#include <cstdint>
#include <cstring>
#include <memory>
#include <new>
#include <type_traits>

namespace coacd
{
    struct ClipSpill { ClipSpill *next; };

    // Host policy for a Clip call. The arena itself can also use fixed storage.
    static inline void *allocate_clip_spill(void *overflow, size_t bytes, size_t alignment)
    {
        auto &head = *static_cast<ClipSpill **>(overflow);
        const size_t header = (sizeof(ClipSpill) + alignment - 1) & ~(alignment - 1);
        if (bytes > PTRDIFF_MAX - header) return nullptr;
        void *block = ::operator new(header + bytes);
        head = ::new (block) ClipSpill{head};
        return static_cast<std::byte *>(block) + header;
    }

    static inline void release_clip_spills(ClipSpill *&head)
    {
        while (head)
        {
            auto *block = head;
            head = block->next;
            ::operator delete(block);
        }
    }

    struct ClipArena
    {
        std::byte *next;
        size_t remaining;
        void *overflow = nullptr;
        void *(*grow)(void *overflow, size_t bytes, size_t alignment) = nullptr;
    };

    template<class T> static T *clip_take(ClipArena &arena, size_t count)
    {
        static_assert(std::is_trivially_copyable_v<T> && alignof(T) <= alignof(std::max_align_t));
        if (count > PTRDIFF_MAX / sizeof(T)) throw std::bad_alloc{};
        if (!count) return nullptr;
        const size_t bytes = count * sizeof(T);
        void *start = arena.next;
        if (std::align(alignof(T), bytes, start, arena.remaining))
        {
            arena.next = static_cast<std::byte *>(start) + bytes;
            arena.remaining -= bytes;
            return ::new (start) T[count];
        }
        auto *block = arena.grow ? arena.grow(arena.overflow, bytes, alignof(T)) : nullptr;
        if (!block) throw std::bad_alloc{};
        return ::new (block) T[count];
    }

    // Plain borrowed descriptor. Only growth writes the backing pointer.
    template<class T> struct ClipRows
    {
        T *rows = nullptr;
        size_t count = 0, capacity = 0;

        size_t size() const { return count; }
        bool empty() const { return !count; }
        const T *data() const { return rows; }
        const T *begin() const { return rows; }
        const T *end() const { return count ? rows + count : rows; }
        const T &operator[](size_t i) const { assert(i < count); return rows[i]; }
        T &operator[](size_t i) { assert(i < count); return rows[i]; }
    };

    template<class T> static void clip_reserve(ClipArena &arena, ClipRows<T> &r, size_t n)
    {
        if (n <= r.capacity) return;
        auto *next = clip_take<T>(arena, n);
        if (r.count) std::memcpy(next, r.rows, r.count * sizeof(T));
        r.rows = next;
        r.capacity = n;
    }

    template<class T> static void clip_zero_rows(ClipArena &arena, ClipRows<T> &r, size_t n)
    {
        clip_reserve(arena, r, n);
        if (n) std::fill_n(r.rows, n, T{});
        r.count = n;
    }

    template<class T> static void clip_push(ClipArena &arena, ClipRows<T> &r, T value)
    {
        constexpr size_t limit = PTRDIFF_MAX / sizeof(T);
        if (r.count == limit) throw std::bad_alloc{};
        if (r.count == r.capacity)
            clip_reserve(arena, r, r.capacity ? r.capacity + std::min(r.capacity, limit - r.capacity) : 1);
        r.rows[r.count++] = value;
    }

    template<class Value> struct ClipTable
    {
        struct Slot { uint64_t key; Value value; };
        Slot *slots = nullptr;
        size_t capacity = 0, count = 0;
    };

    template<class Value> static typename ClipTable<Value>::Slot &clip_table_probe(ClipTable<Value> t, uint64_t key)
    {
        uint64_t h = (key ^ (key >> 30)) * UINT64_C(0xbf58476d1ce4e5b9);
        const size_t mask = t.capacity - 1;
        size_t i = (h ^ (h >> 27)) & mask;
        while (t.slots[i].key && t.slots[i].key != key) i = (i + 1) & mask;
        return t.slots[i];
    }

    template<class Value> static Value *clip_find(ClipTable<Value> t, uint64_t key)
    {
        if (!t.capacity) return nullptr;
        auto &slot = clip_table_probe(t, key + 1);
        return slot.key ? &slot.value : nullptr;
    }

    // Clip keys carry two nonnegative signed IDs, so key+1 cannot wrap.
    template<class Value> static Value &clip_claim(ClipArena &arena, ClipTable<Value> &t, uint64_t key, Value initial = {})
    {
        ++key;
        auto *slot = t.capacity ? &clip_table_probe(t, key) : nullptr;
        if (slot && slot->key) return slot->value;
        if (t.count >= t.capacity - t.capacity / 4)
        {
            using Slot = typename ClipTable<Value>::Slot;
            if (t.capacity > SIZE_MAX / 2) throw std::bad_alloc{};
            const size_t n = t.capacity ? t.capacity * 2 : 8;
            auto *slots = clip_take<Slot>(arena, n);
            for (size_t i = 0; i < n; ++i) slots[i].key = 0;
            const ClipTable<Value> next{slots, n, t.count};
            for (size_t i = 0; i < t.capacity; ++i)
                if (t.slots[i].key) clip_table_probe(next, t.slots[i].key) = t.slots[i];
            t = next;
            slot = &clip_table_probe(t, key);
        }
        *slot = {key, initial};
        ++t.count;
        return slot->value;
    }
}
