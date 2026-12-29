#pragma once

// Functions with two or three string parameters, for benchmark 8 (bench_multi.cpp): the
// question is whether replacing the type of every string parameter of an existing function
// with StringArg is still no worse when there are several of them, of mixed kinds.
//
// Every function takes one pointer-sized parameter first, as a member function takes `this`.
// On x86-64 Linux (SysV) six registers carry the arguments. A StringArg or a string_view takes
// two, a const std::string& or a std::string by value (passed by hidden reference) takes one:
//   two strings:   1 + 2*2 = 5 registers, all fit;
//   three strings: 1 + 3*2 = 7, so the third StringArg or string_view goes on the stack,
//                  while three const std::string& take 4 and still fit.
// Defined in multi_sinks.cpp, a separate translation unit, built without LTO, as in sinks.hpp.
#include <cstddef>
#include <string>
#include <string_view>
#include <zecap/string_arg.hpp>

namespace bench {

struct StdHolder3 {
    std::string a, b, c;
};
struct ZecapHolder3 {
    zecap::String a, b, c;
};

// --- Keeping: each parameter into its own field, a, b, c in order ------------------------------

void multi_keep_by_cref(StdHolder3& h, const std::string& a, const std::string& b);
void multi_keep_by_cref(StdHolder3& h, const std::string& a, const std::string& b, const std::string& c);
void multi_keep_by_view(StdHolder3& h, std::string_view a, std::string_view b);
void multi_keep_by_view(StdHolder3& h, std::string_view a, std::string_view b, std::string_view c);
void multi_keep_by_value(StdHolder3& h, std::string a, std::string b);
void multi_keep_by_value(StdHolder3& h, std::string a, std::string b, std::string c);

// field.assign(std::move(arg)), one after another: the fastest way, but a later argument that
// refers to a field written earlier sees the new text (tests: StringArgAliasingTest).
void multi_keep_by_arg_assign(ZecapHolder3& h, zecap::StringArg a, zecap::StringArg b);
void multi_keep_by_arg_assign(ZecapHolder3& h, zecap::StringArg a, zecap::StringArg b, zecap::StringArg c);

// take() every argument first, then move them into the fields: what a std::string by value
// does, copies at the call, so it behaves the same when an argument refers to a field.
void multi_keep_by_arg_take(ZecapHolder3& h, zecap::StringArg a, zecap::StringArg b);
void multi_keep_by_arg_take(ZecapHolder3& h, zecap::StringArg a, zecap::StringArg b, zecap::StringArg c);

// --- Only reading: the size and both ends of each, summed --------------------------------------

std::size_t multi_read_by_cref(std::size_t seed, const std::string& a, const std::string& b);
std::size_t multi_read_by_cref(std::size_t seed, const std::string& a, const std::string& b, const std::string& c);
std::size_t multi_read_by_view(std::size_t seed, std::string_view a, std::string_view b);
std::size_t multi_read_by_view(std::size_t seed, std::string_view a, std::string_view b, std::string_view c);
std::size_t multi_read_by_value(std::size_t seed, std::string a, std::string b);
std::size_t multi_read_by_value(std::size_t seed, std::string a, std::string b, std::string c);
std::size_t multi_read_by_arg(std::size_t seed, zecap::StringArg a, zecap::StringArg b);
std::size_t multi_read_by_arg(std::size_t seed, zecap::StringArg a, zecap::StringArg b, zecap::StringArg c);

} // namespace bench
