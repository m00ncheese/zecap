#pragma once

// The functions under test, one per way of writing a string parameter. They are defined in
// sinks.cpp, a separate translation unit, and the benchmark binary is built without LTO: every
// call is a real call across a .cpp boundary, the case StringArg is for (a setter in a .cpp
// file, a virtual function). The compiler cannot inline them or specialise them for the
// caller's constants. The S&& templates are defined there too and explicitly instantiated, so
// they are measured under the same conditions; in real code a template lives in a header and
// may be inlined, which these numbers leave out on purpose.
#include <cstddef>
#include <string>
#include <string_view>
#include <zecap/string_arg.hpp>

#include "rc_string.hpp"

#define BENCH_SHORT_LITERAL "AAPL"
// 66 characters: well past the 15 that std::string keeps inline.
#define BENCH_LONG_LITERAL "ORD-2026-12-21-XNAS-0000000000000000000000000000000000000000000001"

namespace bench {

struct StdHolder {
    std::string field;
};
struct ZecapHolder {
    zecap::String field;
};
struct RcHolder {
    RcString field;
};

// --- Keeping a string in a field (benchmarks 1, 2 and assign) -------------------------------

void keep_by_value(StdHolder& h, std::string s);              // move it in
void keep_by_view(StdHolder& h, std::string_view s);          // copy it in (reuses the buffer)
void keep_by_overload(StdHolder& h, const char* s);           // four overloads
void keep_by_overload(StdHolder& h, std::string_view s);
void keep_by_overload(StdHolder& h, const std::string& s);
void keep_by_overload(StdHolder& h, std::string&& s);
template <class S>
void keep_by_forward(StdHolder& h, S&& s);                    // forwarding reference
void keep_by_arg_take(ZecapHolder& h, zecap::StringArg s);    // field = std::move(s).take()
void keep_by_arg_assign(ZecapHolder& h, zecap::StringArg s);  // field.assign(std::move(s))
void keep_by_rc(RcHolder& h, RcString s);                     // model B

// --- Only reading -----------------------------------------------------------------------------

std::size_t read_by_view(std::string_view s);
std::size_t read_by_cref(const std::string& s);
template <class S>
std::size_t read_by_forward(S&& s);
std::size_t read_by_arg(zecap::StringArg s);
std::size_t read_by_rc(const RcString& s);

// --- Through three layers, kept by the last one (benchmark 3) ---------------------------------

void layers_by_value(StdHolder& h, std::string s);
void layers_by_view(StdHolder& h, std::string_view s);
template <class S>
void layers_by_forward(StdHolder& h, S&& s);
void layers_by_arg_take(ZecapHolder& h, zecap::StringArg s);
void layers_by_arg_assign(ZecapHolder& h, zecap::StringArg s);
void layers_by_rc_move(RcHolder& h, RcString s); // each layer passes std::move(s) on
void layers_by_rc_copy(RcHolder& h, RcString s); // each layer passes s on, a copy

} // namespace bench
