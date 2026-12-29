#include "list_sinks.hpp"

#include <ranges>
#include <type_traits>
#include <utility>

#define BENCH_NOINLINE [[gnu::noinline]]

namespace bench {

namespace {
// As in sinks.cpp: the size and both ends of every element.
inline std::size_t touch(std::string_view s) {
    return s.empty() ? 0 : s.size() + static_cast<unsigned char>(s.front()) + static_cast<unsigned char>(s.back());
}
} // namespace

// --- Reading ------------------------------------------------------------------------------------

BENCH_NOINLINE std::size_t read_list_by_vector_cref(const std::vector<std::string>& list) {
    std::size_t n = 0;
    for (const std::string& s : list) {
        n += touch(s);
    }
    return n;
}

BENCH_NOINLINE std::size_t read_list_by_span(std::span<const std::string_view> list) {
    std::size_t n = 0;
    for (std::string_view s : list) {
        n += touch(s);
    }
    return n;
}

template <class R>
BENCH_NOINLINE std::size_t read_list_by_forward(R&& list) {
    std::size_t n = 0;
    for (const auto& s : list) {
        n += touch(std::string_view{s});
    }
    return n;
}

BENCH_NOINLINE std::size_t read_list_by_arg_for_each(StringListArg list) {
    std::size_t n = 0;
    list.for_each([&n](std::string_view s) { n += touch(s); });
    return n;
}

// --- Keeping ------------------------------------------------------------------------------------

BENCH_NOINLINE void keep_list_by_value(StdListHolder& h, std::vector<std::string> list) {
    h.field = std::move(list);
}

BENCH_NOINLINE void keep_list_by_span(StdListHolder& h, std::span<const std::string_view> list) {
    h.field.assign(list.begin(), list.end());
}

template <class R>
BENCH_NOINLINE void keep_list_by_forward(StdListHolder& h, R&& list) {
    if constexpr (std::is_same_v<R, std::vector<std::string>>) { // an rvalue vector: take it whole
        h.field = std::move(list);
    } else {
        h.field.assign(std::ranges::begin(list), std::ranges::end(list));
    }
}

BENCH_NOINLINE void keep_list_by_arg_take(ZecapListHolder& h, StringListArg list) {
    h.field = std::move(list).take();
}

BENCH_NOINLINE void keep_list_by_arg_take_strings(StdListHolder& h, StringListArg list) {
    h.field = std::move(list).take_strings();
}

// The templates for every source in bench_lists.cpp, compiled here like the rest.
template std::size_t read_list_by_forward(LiteralViews&&);
template std::size_t read_list_by_forward(const std::vector<std::string_view>&);
template std::size_t read_list_by_forward(const std::vector<std::string>&);
template std::size_t read_list_by_forward(std::vector<std::string>&&);
template void keep_list_by_forward(StdListHolder&, LiteralViews&&);
template void keep_list_by_forward(StdListHolder&, const std::vector<std::string_view>&);
template void keep_list_by_forward(StdListHolder&, const std::vector<std::string>&);
template void keep_list_by_forward(StdListHolder&, std::vector<std::string>&&);

} // namespace bench
