#include "sinks.hpp"

#include <utility>

// noinline everywhere: even inside this file, each layer stays a separate call.
#define BENCH_NOINLINE [[gnu::noinline]]

namespace bench {

// --- Keeping ------------------------------------------------------------------------------------

BENCH_NOINLINE void keep_by_value(StdHolder& h, std::string s) { h.field = std::move(s); }
BENCH_NOINLINE void keep_by_view(StdHolder& h, std::string_view s) { h.field = s; }
BENCH_NOINLINE void keep_by_overload(StdHolder& h, const char* s) { h.field = s; }
BENCH_NOINLINE void keep_by_overload(StdHolder& h, std::string_view s) { h.field = s; }
BENCH_NOINLINE void keep_by_overload(StdHolder& h, const std::string& s) { h.field = s; }
BENCH_NOINLINE void keep_by_overload(StdHolder& h, std::string&& s) { h.field = std::move(s); }

template <class S>
BENCH_NOINLINE void keep_by_forward(StdHolder& h, S&& s) {
    h.field = std::forward<S>(s);
}

BENCH_NOINLINE void keep_by_arg_take(ZecapHolder& h, zecap::StringArg s) { h.field = std::move(s).take(); }
BENCH_NOINLINE void keep_by_arg_assign(ZecapHolder& h, zecap::StringArg s) { h.field.assign(std::move(s)); }
BENCH_NOINLINE void keep_by_rc(RcHolder& h, RcString s) { h.field = std::move(s); }

// --- Reading ------------------------------------------------------------------------------------

namespace {
// Touches the size and both ends: enough to need the text, not so much that it dominates.
inline std::size_t touch(std::string_view s) {
    return s.empty() ? 0 : s.size() + static_cast<unsigned char>(s.front()) + static_cast<unsigned char>(s.back());
}
} // namespace

BENCH_NOINLINE std::size_t read_by_view(std::string_view s) { return touch(s); }
BENCH_NOINLINE std::size_t read_by_cref(const std::string& s) { return touch(s); }
template <class S>
BENCH_NOINLINE std::size_t read_by_forward(S&& s) {
    return touch(std::string_view{s});
}
BENCH_NOINLINE std::size_t read_by_arg(zecap::StringArg s) { return touch(s.view()); }
BENCH_NOINLINE std::size_t read_by_rc(const RcString& s) { return touch(s.view()); }

// --- Layers -------------------------------------------------------------------------------------
// External linkage and noinline: the compiler may not merge the layers or change their signatures.

namespace detail {
BENCH_NOINLINE void value_3(StdHolder& h, std::string s) { h.field = std::move(s); }
BENCH_NOINLINE void value_2(StdHolder& h, std::string s) { value_3(h, std::move(s)); }

BENCH_NOINLINE void view_3(StdHolder& h, std::string_view s) { h.field = s; }
BENCH_NOINLINE void view_2(StdHolder& h, std::string_view s) { view_3(h, s); }

template <class S>
BENCH_NOINLINE void forward_3(StdHolder& h, S&& s) {
    h.field = std::forward<S>(s);
}
template <class S>
BENCH_NOINLINE void forward_2(StdHolder& h, S&& s) {
    forward_3(h, std::forward<S>(s));
}

BENCH_NOINLINE void arg_take_3(ZecapHolder& h, zecap::StringArg s) { h.field = std::move(s).take(); }
BENCH_NOINLINE void arg_take_2(ZecapHolder& h, zecap::StringArg s) { arg_take_3(h, std::move(s)); }

BENCH_NOINLINE void arg_assign_3(ZecapHolder& h, zecap::StringArg s) { h.field.assign(std::move(s)); }
BENCH_NOINLINE void arg_assign_2(ZecapHolder& h, zecap::StringArg s) { arg_assign_3(h, std::move(s)); }

BENCH_NOINLINE void rc_move_3(RcHolder& h, RcString s) { h.field = std::move(s); }
BENCH_NOINLINE void rc_move_2(RcHolder& h, RcString s) { rc_move_3(h, std::move(s)); }

BENCH_NOINLINE void rc_copy_3(RcHolder& h, RcString s) { h.field = s; }
BENCH_NOINLINE void rc_copy_2(RcHolder& h, RcString s) { rc_copy_3(h, s); }
} // namespace detail

BENCH_NOINLINE void layers_by_value(StdHolder& h, std::string s) { detail::value_2(h, std::move(s)); }
BENCH_NOINLINE void layers_by_view(StdHolder& h, std::string_view s) { detail::view_2(h, s); }
template <class S>
BENCH_NOINLINE void layers_by_forward(StdHolder& h, S&& s) {
    detail::forward_2(h, std::forward<S>(s));
}
BENCH_NOINLINE void layers_by_arg_take(ZecapHolder& h, zecap::StringArg s) { detail::arg_take_2(h, std::move(s)); }
BENCH_NOINLINE void layers_by_arg_assign(ZecapHolder& h, zecap::StringArg s) {
    detail::arg_assign_2(h, std::move(s));
}
BENCH_NOINLINE void layers_by_rc_move(RcHolder& h, RcString s) { detail::rc_move_2(h, std::move(s)); }
BENCH_NOINLINE void layers_by_rc_copy(RcHolder& h, RcString s) { detail::rc_copy_2(h, s); }

// --- Explicit instantiations: the argument types the benchmarks pass --------------------------

using ShortLiteral = const char (&)[sizeof(BENCH_SHORT_LITERAL)];
using LongLiteral = const char (&)[sizeof(BENCH_LONG_LITERAL)];
using StringRef = const std::string&; // an alias, so that S&& collapses to const std::string&

#define BENCH_INSTANTIATE(S)                                         \
    template void keep_by_forward<S>(StdHolder&, S&&);               \
    template std::size_t read_by_forward<S>(S&&);                    \
    template void layers_by_forward<S>(StdHolder&, S&&);

BENCH_INSTANTIATE(ShortLiteral)
BENCH_INSTANTIATE(LongLiteral)
BENCH_INSTANTIATE(std::string_view)
BENCH_INSTANTIATE(StringRef)
BENCH_INSTANTIATE(std::string)

} // namespace bench
