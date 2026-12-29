#pragma once

// A function that always reads the string and keeps it only sometimes, for bench_maybe.cpp: a
// cache that stores the key on a miss, a setter that writes only when the value changed, a
// registry that keeps a name the first time it is seen. No usual signature fits both halves:
//   std::string_view           reads for free, but a temporary is copied when it is kept;
//   const std::string&         a literal or a view becomes a temporary std::string on every call;
//   std::string by value       every call builds a std::string, even when it is only read;
// StringArg reads through view() and decides at the moment it keeps: move a temporary, keep a
// literal as it is, copy the rest.
//
// When to keep is decided inside the function, from the holder's own state, as a cache decides
// on a miss: every `period`-th call keeps. The pattern is regular, so the branch is predicted
// alike for every style. Defined in maybe_sinks.cpp, a separate translation unit, built without
// LTO, as in sinks.hpp.
#include <cstddef>
#include <string>
#include <string_view>
#include <zecap/string_arg.hpp>

namespace bench {

struct MaybeStdHolder {
    std::string field;
    unsigned period = 1;
    unsigned tick = 0;
};
struct MaybeZecapHolder {
    zecap::String field;
    unsigned period = 1;
    unsigned tick = 0;
};

// Each reads the size and both ends, keeps the string into the field if it is due, and returns
// what it read.
std::size_t maybe_keep_by_view(MaybeStdHolder& h, std::string_view s);    // copy when kept
std::size_t maybe_keep_by_cref(MaybeStdHolder& h, const std::string& s);  // copy when kept
std::size_t maybe_keep_by_value(MaybeStdHolder& h, std::string s);        // move when kept
std::size_t maybe_keep_by_arg(MaybeZecapHolder& h, zecap::StringArg s);   // field.assign(std::move(s))

// The hand-written best: one overload per kind of source. A literal goes through an inline
// overload in the header, so that its length is known at the call, to the string_view one.
std::size_t maybe_keep_by_overload(MaybeStdHolder& h, std::string_view s);
std::size_t maybe_keep_by_overload(MaybeStdHolder& h, const std::string& s);
std::size_t maybe_keep_by_overload(MaybeStdHolder& h, std::string&& s);
inline std::size_t maybe_keep_by_overload(MaybeStdHolder& h, const char* s) {
    return maybe_keep_by_overload(h, std::string_view{s});
}

} // namespace bench
