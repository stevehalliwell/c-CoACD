#pragma once

#include "deps.h"

#include <array>
#include <cstring>
#include <limits>
#include <new>
#include <span>
#include <stdexcept>

namespace coacd::deps_detail
{
    template<class Rows>
    deps_rows borrow(const Rows &rows)
    {
        using Row = typename Rows::value_type;
        static_assert(sizeof(Row) == sizeof(typename Row::value_type) * std::tuple_size_v<Row>);
        return {std::as_bytes(std::span(rows)).data(), rows.size(), sizeof(Row)};
    }

    template<class T>
    const T *row(deps_rows rows, size_t i)
    {
        return reinterpret_cast<const T *>(static_cast<const unsigned char *>(rows.data) + i * rows.stride);
    }

    template<class T, size_t N>
    std::array<T, N> read(deps_rows rows, size_t i)
    {
        std::array<T, N> result;
        std::memcpy(result.data(), row<T>(rows, i), sizeof(T) * N);
        return result;
    }

    template<class Rows>
    deps_output output(Rows &rows)
    {
        using Row = typename Rows::value_type;
        static_assert(sizeof(Row) == sizeof(typename Row::value_type) * std::tuple_size_v<Row>);
        return {std::as_writable_bytes(std::span(rows)).data(), rows.size(), rows.size(), &rows,
                [](void *context, size_t capacity) -> void * {
                    auto &v = *static_cast<Rows *>(context);
                    try { v.resize(capacity); }
                    catch (const std::bad_alloc &) { return nullptr; }
                    catch (const std::length_error &) { return nullptr; }
                    return std::as_writable_bytes(std::span(v)).data();
                }};
    }

    template<class T, size_t N>
    void append(deps_output &out, const std::array<T, N> &value)
    {
        constexpr size_t width = sizeof(T) * N;
        if (out.size == out.capacity)
        {
            constexpr size_t limit = std::numeric_limits<size_t>::max() / width;
            if (!out.grow || out.size >= limit) throw std::bad_alloc{};
            const size_t increment = out.size / 2 + 1;
            const size_t next = increment > limit - out.size ? limit : out.size + increment;
            void *storage = out.grow(out.context, next);
            if (!storage) throw std::bad_alloc{};
            out.data = storage;
            out.capacity = next;
        }
        std::memcpy(static_cast<unsigned char *>(out.data) + out.size * width, value.data(), width);
        ++out.size;
    }

    template<class Work>
    deps_status status(Work &&work) noexcept
    {
        try { return work(); }
        catch (const std::bad_alloc &) { return DEPS_OUT_OF_MEMORY; }
        catch (...) { return DEPS_ERROR; }
    }

    inline void require(deps_status result)
    {
        if (result == DEPS_OK) return;
        if (result == DEPS_OUT_OF_MEMORY) throw std::bad_alloc{};
        throw std::runtime_error("Dependency operation failed");
    }
}
