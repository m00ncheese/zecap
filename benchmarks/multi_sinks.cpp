#include "multi_sinks.hpp"

#include <utility>

#define BENCH_NOINLINE [[gnu::noinline]]

namespace bench {

// --- Keeping ------------------------------------------------------------------------------------

BENCH_NOINLINE void multi_keep_by_cref(StdHolder3& h, const std::string& a, const std::string& b) {
    h.a = a;
    h.b = b;
}
BENCH_NOINLINE void multi_keep_by_cref(StdHolder3& h, const std::string& a, const std::string& b,
                                       const std::string& c) {
    h.a = a;
    h.b = b;
    h.c = c;
}

BENCH_NOINLINE void multi_keep_by_view(StdHolder3& h, std::string_view a, std::string_view b) {
    h.a = a;
    h.b = b;
}
BENCH_NOINLINE void multi_keep_by_view(StdHolder3& h, std::string_view a, std::string_view b, std::string_view c) {
    h.a = a;
    h.b = b;
    h.c = c;
}

BENCH_NOINLINE void multi_keep_by_value(StdHolder3& h, std::string a, std::string b) {
    h.a = std::move(a);
    h.b = std::move(b);
}
BENCH_NOINLINE void multi_keep_by_value(StdHolder3& h, std::string a, std::string b, std::string c) {
    h.a = std::move(a);
    h.b = std::move(b);
    h.c = std::move(c);
}

BENCH_NOINLINE void multi_keep_by_arg_assign(ZecapHolder3& h, zecap::StringArg a, zecap::StringArg b) {
    h.a.assign(std::move(a));
    h.b.assign(std::move(b));
}
BENCH_NOINLINE void multi_keep_by_arg_assign(ZecapHolder3& h, zecap::StringArg a, zecap::StringArg b,
                                             zecap::StringArg c) {
    h.a.assign(std::move(a));
    h.b.assign(std::move(b));
    h.c.assign(std::move(c));
}

BENCH_NOINLINE void multi_keep_by_arg_take(ZecapHolder3& h, zecap::StringArg a, zecap::StringArg b) {
    zecap::String ta = std::move(a).take();
    zecap::String tb = std::move(b).take();
    h.a = std::move(ta);
    h.b = std::move(tb);
}
BENCH_NOINLINE void multi_keep_by_arg_take(ZecapHolder3& h, zecap::StringArg a, zecap::StringArg b,
                                           zecap::StringArg c) {
    zecap::String ta = std::move(a).take();
    zecap::String tb = std::move(b).take();
    zecap::String tc = std::move(c).take();
    h.a = std::move(ta);
    h.b = std::move(tb);
    h.c = std::move(tc);
}

// --- Reading ------------------------------------------------------------------------------------

namespace {
// As in sinks.cpp: the size and both ends.
inline std::size_t touch(std::string_view s) {
    return s.empty() ? 0 : s.size() + static_cast<unsigned char>(s.front()) + static_cast<unsigned char>(s.back());
}
} // namespace

BENCH_NOINLINE std::size_t multi_read_by_cref(std::size_t seed, const std::string& a, const std::string& b) {
    return seed + touch(a) + touch(b);
}
BENCH_NOINLINE std::size_t multi_read_by_cref(std::size_t seed, const std::string& a, const std::string& b,
                                              const std::string& c) {
    return seed + touch(a) + touch(b) + touch(c);
}

BENCH_NOINLINE std::size_t multi_read_by_view(std::size_t seed, std::string_view a, std::string_view b) {
    return seed + touch(a) + touch(b);
}
BENCH_NOINLINE std::size_t multi_read_by_view(std::size_t seed, std::string_view a, std::string_view b,
                                              std::string_view c) {
    return seed + touch(a) + touch(b) + touch(c);
}

BENCH_NOINLINE std::size_t multi_read_by_value(std::size_t seed, std::string a, std::string b) {
    return seed + touch(a) + touch(b);
}
BENCH_NOINLINE std::size_t multi_read_by_value(std::size_t seed, std::string a, std::string b, std::string c) {
    return seed + touch(a) + touch(b) + touch(c);
}

BENCH_NOINLINE std::size_t multi_read_by_arg(std::size_t seed, zecap::StringArg a, zecap::StringArg b) {
    return seed + touch(a.view()) + touch(b.view());
}
BENCH_NOINLINE std::size_t multi_read_by_arg(std::size_t seed, zecap::StringArg a, zecap::StringArg b,
                                             zecap::StringArg c) {
    return seed + touch(a.view()) + touch(b.view()) + touch(c.view());
}

} // namespace bench
