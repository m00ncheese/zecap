// list_any: a list of strings as a parameter, type erasure against StringListArg. Names:
//   list_any/read/<n>/<length>/<source>/<style>   a function that only reads every element
//   list_any/keep/<n>/<length>/<source>/<style>   a function that keeps the list in a new object,
//                                                 a std::vector<std::string>
//
// n: 8 elements, as in bench_lists.cpp, or 128, to tell a cost per call from a cost per element.
// Length: short - 4 characters, inside the small string buffer; long - 42, past it.
// Sources, the same text in each, as in bench_lists.cpp:
//   literal - string literals, for 8 only: nobody writes 128 literals into one call.
//             f({"AAPL", ...}) where the signature allows it, otherwise
//             std::array<std::string_view, 8>, which is what a caller has to write. For any_view
//             a named one: from a temporary array any_view would make an owning view, too big
//             for its inline buffer, and allocate.
//   view    - const std::vector<std::string_view>&, views into a received message
//   lvalue  - const std::vector<std::string>&
//   rvalue  - a temporary std::vector<std::string>, built from the message on every iteration;
//             building it is in the time of every style alike
//
// Styles: those of bench_lists.cpp (vector_cref or by_value, span, forward, arg_for_each or
// arg_take_strings), and the two type erasures of list_erasure.hpp, any_view and callback.
// Reading from an lvalue also has any_view_ref, the control of list_erasure.hpp: an any_view of
// std::string references, whose iterator returns a pointer instead of an optional view.
// A signature that cannot take the source directly gets what its caller would have to build,
// in the time: a std::vector<std::string> or a std::vector<std::string_view>.
#include "bench_common.hpp"
#include "list_erasure.hpp"

#include <string>
#include <vector>

namespace bench {
namespace {

std::string padded(std::size_t i, std::size_t width) {
    std::string number = std::to_string(i);
    return std::string(width - number.size(), '0') + number;
}

// The texts: for 8, the literals of bench_lists.cpp; for more, made up with the same lengths.
template <std::size_t N, Length L>
std::vector<std::string> texts() {
    if constexpr (N == list_size) {
        const std::vector<std::string_view> literals = L == Length::short_text
                                                           ? std::vector<std::string_view>{BENCH_SHORT_LIST}
                                                           : std::vector<std::string_view>{BENCH_LONG_LIST};
        return {literals.begin(), literals.end()};
    } else {
        std::vector<std::string> out;
        for (std::size_t i = 0; i < N; ++i) {
            out.push_back(L == Length::short_text ? "S" + padded(i, 3) : "ORD-2026-12-21-XNAS-" + padded(i, 22));
        }
        return out;
    }
}

template <std::size_t N, Length L>
const std::vector<std::string_view>& list_views() {
    static const std::vector<std::string_view> views = [] {
        // One buffer, as if the whole list arrived in one message.
        static std::string buffer;
        const std::vector<std::string> list = texts<N, L>();
        for (const std::string& s : list) {
            buffer += '|';
            buffer += s;
        }
        std::vector<std::string_view> out;
        std::size_t pos = 0;
        for (const std::string& s : list) {
            out.push_back(std::string_view{buffer}.substr(pos + 1, s.size()));
            pos += 1 + s.size();
        }
        return out;
    }();
    return views;
}

template <std::size_t N, Length L>
const std::vector<std::string>& list_strings() {
    static const std::vector<std::string> strings(list_views<N, L>().begin(), list_views<N, L>().end());
    return strings;
}

template <std::size_t N, Length L>
std::vector<std::string> make_list() {
    const auto& views = list_views<N, L>();
    return {views.begin(), views.end()};
}

std::vector<std::string_view> views_of(const std::vector<std::string>& strings) {
    return {strings.begin(), strings.end()};
}

std::vector<std::string> strings_of(const std::vector<std::string_view>& views) {
    return {views.begin(), views.end()};
}

template <std::size_t N, Length L>
void build_sources() {
    list_views<N, L>();
    list_strings<N, L>();
}

template <class Call>
void register_read(const std::string& name, Call call) {
    register_benchmark("list_any/read/" + name, [call](benchmark::State& state) { run_read(state, call); });
}

template <class Call>
void register_keep(const std::string& name, Call call) {
    register_benchmark("list_any/keep/" + name, [call](benchmark::State& state) {
        run_fresh<StdListHolder>(state, call);
    });
}

// clang-format off
#define BENCH_LIST_ANY_READ_LITERAL(NAME, LIST)                                                                    \
    register_read(NAME "/literal/vector_cref", [] { return read_list_by_vector_cref({LIST}); });                    \
    register_read(NAME "/literal/span", [] { return read_list_by_span(LiteralViews{LIST}); });                      \
    register_read(NAME "/literal/forward", [] { return read_list_by_forward(LiteralViews{LIST}); });                \
    register_read(NAME "/literal/arg_for_each", [] { return read_list_by_arg_for_each({LIST}); });                  \
    register_read(NAME "/literal/any_view", [] { const LiteralViews list{LIST}; return read_list_by_any_view(list); }); \
    register_read(NAME "/literal/callback", [] { return read_list_by_callback(StringListIterableView{LiteralViews{LIST}}); });

#define BENCH_LIST_ANY_READ(NAME, N, L)                                                                            \
    register_read(NAME "/view/vector_cref", [] { return read_list_by_vector_cref(strings_of(list_views<N, L>())); }); \
    register_read(NAME "/view/span", [] { return read_list_by_span(list_views<N, L>()); });                        \
    register_read(NAME "/view/forward", [] { return read_list_by_forward(list_views<N, L>()); });                  \
    register_read(NAME "/view/arg_for_each", [] { return read_list_by_arg_for_each(list_views<N, L>()); });        \
    register_read(NAME "/view/any_view", [] { return read_list_by_any_view(list_views<N, L>()); });                \
    register_read(NAME "/view/callback", [] { return read_list_by_callback(StringListIterableView{list_views<N, L>()}); }); \
    register_read(NAME "/lvalue/vector_cref", [] { return read_list_by_vector_cref(list_strings<N, L>()); });      \
    register_read(NAME "/lvalue/span", [] { return read_list_by_span(views_of(list_strings<N, L>())); });          \
    register_read(NAME "/lvalue/forward", [] { return read_list_by_forward(list_strings<N, L>()); });              \
    register_read(NAME "/lvalue/arg_for_each", [] { return read_list_by_arg_for_each(list_strings<N, L>()); });    \
    register_read(NAME "/lvalue/any_view", [] { return read_list_by_any_view(list_strings<N, L>()); });            \
    register_read(NAME "/lvalue/any_view_ref", [] { return read_list_by_any_view_ref(list_strings<N, L>()); });    \
    register_read(NAME "/lvalue/callback", [] { return read_list_by_callback(StringListIterableView{list_strings<N, L>()}); }); \
    register_read(NAME "/rvalue/vector_cref", [] { return read_list_by_vector_cref(make_list<N, L>()); });         \
    register_read(NAME "/rvalue/span", [] { return read_list_by_span(views_of(make_list<N, L>())); });             \
    register_read(NAME "/rvalue/forward", [] { return read_list_by_forward(make_list<N, L>()); });                 \
    register_read(NAME "/rvalue/arg_for_each", [] { return read_list_by_arg_for_each(make_list<N, L>()); });       \
    register_read(NAME "/rvalue/any_view", [] { return read_list_by_any_view(make_list<N, L>()); });               \
    register_read(NAME "/rvalue/callback", [] { return read_list_by_callback(StringListIterableView{make_list<N, L>()}); });

#define BENCH_LIST_ANY_KEEP_LITERAL(NAME, LIST)                                                                    \
    register_keep(NAME "/literal/by_value", [](StdListHolder& h) { keep_list_by_value(h, {LIST}); });               \
    register_keep(NAME "/literal/span", [](StdListHolder& h) { keep_list_by_span(h, LiteralViews{LIST}); });        \
    register_keep(NAME "/literal/forward", [](StdListHolder& h) { keep_list_by_forward(h, LiteralViews{LIST}); });  \
    register_keep(NAME "/literal/arg_take_strings", [](StdListHolder& h) { keep_list_by_arg_take_strings(h, {LIST}); }); \
    register_keep(NAME "/literal/any_view", [](StdListHolder& h) { const LiteralViews list{LIST}; keep_list_by_any_view(h, list); }); \
    register_keep(NAME "/literal/callback", [](StdListHolder& h) { keep_list_by_callback(h, StringListIterableView{LiteralViews{LIST}}); });

#define BENCH_LIST_ANY_KEEP(NAME, N, L)                                                                            \
    register_keep(NAME "/view/by_value", [](StdListHolder& h) { keep_list_by_value(h, strings_of(list_views<N, L>())); }); \
    register_keep(NAME "/view/span", [](StdListHolder& h) { keep_list_by_span(h, list_views<N, L>()); });          \
    register_keep(NAME "/view/forward", [](StdListHolder& h) { keep_list_by_forward(h, list_views<N, L>()); });    \
    register_keep(NAME "/view/arg_take_strings", [](StdListHolder& h) { keep_list_by_arg_take_strings(h, list_views<N, L>()); }); \
    register_keep(NAME "/view/any_view", [](StdListHolder& h) { keep_list_by_any_view(h, list_views<N, L>()); });  \
    register_keep(NAME "/view/callback", [](StdListHolder& h) { keep_list_by_callback(h, StringListIterableView{list_views<N, L>()}); }); \
    register_keep(NAME "/lvalue/by_value", [](StdListHolder& h) { keep_list_by_value(h, list_strings<N, L>()); }); \
    register_keep(NAME "/lvalue/span", [](StdListHolder& h) { keep_list_by_span(h, views_of(list_strings<N, L>())); }); \
    register_keep(NAME "/lvalue/forward", [](StdListHolder& h) { keep_list_by_forward(h, list_strings<N, L>()); }); \
    register_keep(NAME "/lvalue/arg_take_strings", [](StdListHolder& h) { keep_list_by_arg_take_strings(h, list_strings<N, L>()); }); \
    register_keep(NAME "/lvalue/any_view", [](StdListHolder& h) { keep_list_by_any_view(h, list_strings<N, L>()); }); \
    register_keep(NAME "/lvalue/callback", [](StdListHolder& h) { keep_list_by_callback(h, StringListIterableView{list_strings<N, L>()}); }); \
    register_keep(NAME "/rvalue/by_value", [](StdListHolder& h) { keep_list_by_value(h, make_list<N, L>()); });    \
    register_keep(NAME "/rvalue/span", [](StdListHolder& h) { keep_list_by_span(h, views_of(make_list<N, L>())); }); \
    register_keep(NAME "/rvalue/forward", [](StdListHolder& h) { keep_list_by_forward(h, make_list<N, L>()); });   \
    register_keep(NAME "/rvalue/arg_take_strings", [](StdListHolder& h) { keep_list_by_arg_take_strings(h, make_list<N, L>()); }); \
    register_keep(NAME "/rvalue/any_view", [](StdListHolder& h) { keep_list_by_any_view(h, make_list<N, L>()); }); \
    register_keep(NAME "/rvalue/callback", [](StdListHolder& h) { keep_list_by_callback(h, StringListIterableView{make_list<N, L>()}); });
// clang-format on

[[maybe_unused]] const bool registered = [] {
    // The sources are built here, before any benchmark runs, not in the first one's time.
    build_sources<8, Length::short_text>();
    build_sources<8, Length::long_text>();
    build_sources<128, Length::short_text>();
    build_sources<128, Length::long_text>();

    BENCH_LIST_ANY_READ_LITERAL("8/short", BENCH_SHORT_LIST)
    BENCH_LIST_ANY_READ("8/short", 8, Length::short_text)
    BENCH_LIST_ANY_READ_LITERAL("8/long", BENCH_LONG_LIST)
    BENCH_LIST_ANY_READ("8/long", 8, Length::long_text)
    BENCH_LIST_ANY_READ("128/short", 128, Length::short_text)
    BENCH_LIST_ANY_READ("128/long", 128, Length::long_text)

    BENCH_LIST_ANY_KEEP_LITERAL("8/short", BENCH_SHORT_LIST)
    BENCH_LIST_ANY_KEEP("8/short", 8, Length::short_text)
    BENCH_LIST_ANY_KEEP_LITERAL("8/long", BENCH_LONG_LIST)
    BENCH_LIST_ANY_KEEP("8/long", 8, Length::long_text)
    BENCH_LIST_ANY_KEEP("128/short", 128, Length::short_text)
    BENCH_LIST_ANY_KEEP("128/long", 128, Length::long_text)
    return true;
}();

} // namespace
} // namespace bench
