#include "maybe_sinks.hpp"

#include <utility>

#define BENCH_NOINLINE [[gnu::noinline]]

namespace bench {
namespace {

// As in sinks.cpp: the size and both ends.
inline std::size_t touch(std::string_view s) {
    return s.empty() ? 0 : s.size() + static_cast<unsigned char>(s.front()) + static_cast<unsigned char>(s.back());
}

// Every period-th call is due to keep.
template <class Holder>
inline bool due(Holder& h) {
    if (++h.tick != h.period) {
        return false;
    }
    h.tick = 0;
    return true;
}

} // namespace

BENCH_NOINLINE std::size_t maybe_keep_by_view(MaybeStdHolder& h, std::string_view s) {
    const std::size_t read = touch(s);
    if (due(h)) {
        h.field = s;
    }
    return read;
}

BENCH_NOINLINE std::size_t maybe_keep_by_cref(MaybeStdHolder& h, const std::string& s) {
    const std::size_t read = touch(s);
    if (due(h)) {
        h.field = s;
    }
    return read;
}

BENCH_NOINLINE std::size_t maybe_keep_by_value(MaybeStdHolder& h, std::string s) {
    const std::size_t read = touch(s);
    if (due(h)) {
        h.field = std::move(s);
    }
    return read;
}

BENCH_NOINLINE std::size_t maybe_keep_by_arg(MaybeZecapHolder& h, zecap::StringArg s) {
    const std::size_t read = touch(s.view());
    if (due(h)) {
        h.field.assign(std::move(s));
    }
    return read;
}

BENCH_NOINLINE std::size_t maybe_keep_by_overload(MaybeStdHolder& h, std::string_view s) {
    const std::size_t read = touch(s);
    if (due(h)) {
        h.field = s;
    }
    return read;
}

BENCH_NOINLINE std::size_t maybe_keep_by_overload(MaybeStdHolder& h, const std::string& s) {
    const std::size_t read = touch(s);
    if (due(h)) {
        h.field = s;
    }
    return read;
}

BENCH_NOINLINE std::size_t maybe_keep_by_overload(MaybeStdHolder& h, std::string&& s) {
    const std::size_t read = touch(s);
    if (due(h)) {
        h.field = std::move(s);
    }
    return read;
}

} // namespace bench
