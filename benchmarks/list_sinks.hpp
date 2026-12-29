#pragma once

// Benchmark 7: a list of strings as a parameter. The functions under test, one per way of
// writing the parameter, are defined in list_sinks.cpp, a separate translation unit, for the
// same reason as in sinks.hpp: every call is a real call across a .cpp boundary.
#include <array>
#include <cstddef>
#include <span>
#include <string>
#include <string_view>
#include <vector>
#include <zecap/string.hpp>

#include "string_list_arg.hpp"

// Eight elements. Short: 4 characters, inside the small string buffer of std::string.
// Long: 42 characters, past the 15 characters std::string keeps inline.
#define BENCH_SHORT_LIST "AAPL", "MSFT", "GOOG", "AMZN", "NVDA", "META", "TSLA", "INTC"
#define BENCH_LONG_LIST                                                                                        \
    "ORD-2026-12-21-XNAS-0000000000000000000001", "ORD-2026-12-21-XNAS-0000000000000000000002",                \
        "ORD-2026-12-21-XNAS-0000000000000000000003", "ORD-2026-12-21-XNAS-0000000000000000000004",            \
        "ORD-2026-12-21-XNAS-0000000000000000000005", "ORD-2026-12-21-XNAS-0000000000000000000006",            \
        "ORD-2026-12-21-XNAS-0000000000000000000007", "ORD-2026-12-21-XNAS-0000000000000000000008"

namespace bench {

inline constexpr std::size_t list_size = 8;

// What a caller with literals writes for a span or a template: f({"AAPL", ...}) does not
// compile with std::span<const std::string_view> before C++26, nor with a template.
using LiteralViews = std::array<std::string_view, list_size>;

struct StdListHolder {
    std::vector<std::string> field;
};
struct ZecapListHolder {
    std::vector<zecap::String> field;
};

// --- Only reading: every element is touched ---------------------------------------------------

std::size_t read_list_by_vector_cref(const std::vector<std::string>& list);
std::size_t read_list_by_span(std::span<const std::string_view> list);
template <class R>
std::size_t read_list_by_forward(R&& list);
std::size_t read_list_by_arg_for_each(StringListArg list); // for_each: the kind looked at once

// --- Keeping the list in a field ----------------------------------------------------------------

void keep_list_by_value(StdListHolder& h, std::vector<std::string> list);      // move it in
void keep_list_by_span(StdListHolder& h, std::span<const std::string_view> list); // copy it in
template <class R>
void keep_list_by_forward(StdListHolder& h, R&& list); // moves an rvalue vector, copies the rest
void keep_list_by_arg_take(ZecapListHolder& h, StringListArg list);          // vector<zecap::String>
void keep_list_by_arg_take_strings(StdListHolder& h, StringListArg list);    // vector<std::string>

} // namespace bench
