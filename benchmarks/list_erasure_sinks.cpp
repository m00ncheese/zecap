#include "list_erasure.hpp"

#define BENCH_NOINLINE [[gnu::noinline]]

namespace bench {

namespace {
// As in list_sinks.cpp: the size and both ends of every element.
inline std::size_t touch(std::string_view s) {
    return s.empty() ? 0 : s.size() + static_cast<unsigned char>(s.front()) + static_cast<unsigned char>(s.back());
}
} // namespace

// --- Reading ------------------------------------------------------------------------------------

BENCH_NOINLINE std::size_t read_list_by_any_view(StringAnyView list) {
    std::size_t n = 0;
    for (std::string_view s : list) {
        n += touch(s);
    }
    return n;
}

BENCH_NOINLINE std::size_t read_list_by_any_view_ref(StringRefAnyView list) {
    std::size_t n = 0;
    for (const std::string& s : list) {
        n += touch(s);
    }
    return n;
}

BENCH_NOINLINE std::size_t read_list_by_callback(const StringListIterable& list) {
    std::size_t n = 0;
    list.for_each([&n](std::string_view s) { n += touch(s); });
    return n;
}

// --- Keeping ------------------------------------------------------------------------------------

BENCH_NOINLINE void keep_list_by_any_view(StdListHolder& h, StringAnyView list) {
    h.field.clear();
    h.field.reserve(list.size());
    for (std::string_view s : list) {
        h.field.emplace_back(s);
    }
}

BENCH_NOINLINE void keep_list_by_callback(StdListHolder& h, const StringListIterable& list) {
    h.field.clear();
    h.field.reserve(list.size());
    list.for_each([&h](std::string_view s) { h.field.emplace_back(s); });
}

} // namespace bench
