#pragma once
#include <exception>
#include <atomic>
#include <iostream>
#include <string_view>
namespace coacd
{
    namespace logger
    {

        inline std::atomic<bool> quiet{false};

        template <typename Arg, typename... Args>
        void doPrint(std::ostream& out, Arg&& arg, Args&&... args)
        {
            if (quiet.load(std::memory_order_relaxed)) return;
            out << std::forward<Arg>(arg);
            using expander = int[];
            (void)expander{0, (void(out << ',' << std::forward<Args>(args)), 0)...};
            out << std::endl;
        }

        template <typename... Args>
        inline void info(std::string_view fmt, const Args &...args)
        {
            doPrint(std::cout, fmt, args...);
        };

        template <typename... Args>
        inline void warn(std::string_view fmt, const Args &...args)
        {
            doPrint(std::cout, fmt, args...);
        };

        template <typename... Args>
        inline void error(std::string_view fmt, const Args &...args)
        {
            doPrint(std::cout, fmt, args...);
        };

        template <typename... Args>
        inline void critical(std::string_view fmt, const Args &...args)
        {
            doPrint(std::cout, fmt, args...);
        };

    } // namespace logger
} // namespace coacd