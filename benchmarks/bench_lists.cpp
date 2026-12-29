// list_read, list_keep: a list of 8 strings as a parameter. Names:
//   list_read/<length>/<source>/<style>         a function that only reads every element
//   list_keep/fresh/<length>/<source>/<style>   a function that keeps the list in a new object
//
// Sources, the same text in each:
//   literal - string literals: f({"AAPL", ...}) where the signature allows it, otherwise
//             std::array<std::string_view, 8>{"AAPL", ...}, which is what a caller has to write
//   view    - const std::vector<std::string_view>&, views into a received message
//   lvalue  - const std::vector<std::string>&
//   rvalue  - a temporary std::vector<std::string>, built from the message on every iteration;
//             building it is in the time of every style alike
//
// Styles: vector_cref (const std::vector<std::string>&), by_value (std::vector<std::string>),
// span (std::span<const std::string_view>), forward (a template R&&), and the prototype
// StringListArg: arg_for_each, arg_take (keeps std::vector<zecap::String>),
// arg_take_strings (keeps std::vector<std::string>). A signature that cannot take the source
// directly gets what its caller would have to build: a std::vector<std::string> or a
// std::vector<std::string_view>, in the time.
#include "bench_common.hpp"
#include "list_sinks.hpp"

namespace bench {
namespace {

template <Length L>
const std::vector<std::string_view>& list_views() {
    static const std::vector<std::string_view> views = [] {
        // One buffer, as if the whole list arrived in one message.
        static const std::vector<std::string_view> literals =
            L == Length::short_text ? std::vector<std::string_view>{BENCH_SHORT_LIST}
                                    : std::vector<std::string_view>{BENCH_LONG_LIST};
        static std::string buffer;
        for (std::string_view s : literals) {
            buffer += '|';
            buffer += s;
        }
        std::vector<std::string_view> out;
        std::size_t pos = 0;
        for (std::string_view s : literals) {
            out.push_back(std::string_view{buffer}.substr(pos + 1, s.size()));
            pos += 1 + s.size();
        }
        return out;
    }();
    return views;
}

template <Length L>
const std::vector<std::string>& list_strings() {
    static const std::vector<std::string> strings(list_views<L>().begin(), list_views<L>().end());
    return strings;
}

template <Length L>
std::vector<std::string> make_list() {
    const auto& views = list_views<L>();
    return {views.begin(), views.end()};
}

std::vector<std::string_view> views_of(const std::vector<std::string>& strings) {
    return {strings.begin(), strings.end()};
}

std::vector<std::string> strings_of(const std::vector<std::string_view>& views) {
    return {views.begin(), views.end()};
}

template <class Call>
void register_list_read(const std::string& name, Call call) {
    register_benchmark("list_read/" + name, [call](benchmark::State& state) { run_read(state, call); });
}

template <class Holder, class Call>
void register_list_keep(const std::string& name, Call call) {
    register_benchmark("list_keep/fresh/" + name, [call](benchmark::State& state) {
        run_fresh<Holder>(state, call);
    });
}

// clang-format off
#define BENCH_LIST_READ_CASES(LEN, L, LIST)                                                                   \
    register_list_read(LEN "/literal/vector_cref", [] { return read_list_by_vector_cref({LIST}); });           \
    register_list_read(LEN "/literal/span", [] { return read_list_by_span(LiteralViews{LIST}); });             \
    register_list_read(LEN "/literal/forward", [] { return read_list_by_forward(LiteralViews{LIST}); });       \
    register_list_read(LEN "/literal/arg_for_each", [] { return read_list_by_arg_for_each({LIST}); });         \
    register_list_read(LEN "/view/vector_cref", [] { return read_list_by_vector_cref(strings_of(list_views<L>())); }); \
    register_list_read(LEN "/view/span", [] { return read_list_by_span(list_views<L>()); });                   \
    register_list_read(LEN "/view/forward", [] { return read_list_by_forward(list_views<L>()); });             \
    register_list_read(LEN "/view/arg_for_each", [] { return read_list_by_arg_for_each(list_views<L>()); });   \
    register_list_read(LEN "/lvalue/vector_cref", [] { return read_list_by_vector_cref(list_strings<L>()); }); \
    register_list_read(LEN "/lvalue/span", [] { return read_list_by_span(views_of(list_strings<L>())); });     \
    register_list_read(LEN "/lvalue/forward", [] { return read_list_by_forward(list_strings<L>()); });         \
    register_list_read(LEN "/lvalue/arg_for_each", [] { return read_list_by_arg_for_each(list_strings<L>()); }); \
    register_list_read(LEN "/rvalue/vector_cref", [] { return read_list_by_vector_cref(make_list<L>()); });    \
    register_list_read(LEN "/rvalue/span", [] { return read_list_by_span(views_of(make_list<L>())); });        \
    register_list_read(LEN "/rvalue/forward", [] { return read_list_by_forward(make_list<L>()); });            \
    register_list_read(LEN "/rvalue/arg_for_each", [] { return read_list_by_arg_for_each(make_list<L>()); });

#define BENCH_LIST_KEEP_CASES(LEN, L, LIST)                                                                   \
    register_list_keep<StdListHolder>(LEN "/literal/by_value", [](auto& h) { keep_list_by_value(h, {LIST}); });          \
    register_list_keep<StdListHolder>(LEN "/literal/span", [](auto& h) { keep_list_by_span(h, LiteralViews{LIST}); });   \
    register_list_keep<StdListHolder>(LEN "/literal/forward", [](auto& h) { keep_list_by_forward(h, LiteralViews{LIST}); }); \
    register_list_keep<ZecapListHolder>(LEN "/literal/arg_take", [](auto& h) { keep_list_by_arg_take(h, {LIST}); });    \
    register_list_keep<StdListHolder>(LEN "/literal/arg_take_strings", [](auto& h) { keep_list_by_arg_take_strings(h, {LIST}); }); \
    register_list_keep<StdListHolder>(LEN "/view/by_value", [](auto& h) { keep_list_by_value(h, strings_of(list_views<L>())); }); \
    register_list_keep<StdListHolder>(LEN "/view/span", [](auto& h) { keep_list_by_span(h, list_views<L>()); });         \
    register_list_keep<StdListHolder>(LEN "/view/forward", [](auto& h) { keep_list_by_forward(h, list_views<L>()); });   \
    register_list_keep<ZecapListHolder>(LEN "/view/arg_take", [](auto& h) { keep_list_by_arg_take(h, list_views<L>()); }); \
    register_list_keep<StdListHolder>(LEN "/view/arg_take_strings", [](auto& h) { keep_list_by_arg_take_strings(h, list_views<L>()); }); \
    register_list_keep<StdListHolder>(LEN "/lvalue/by_value", [](auto& h) { keep_list_by_value(h, list_strings<L>()); }); \
    register_list_keep<StdListHolder>(LEN "/lvalue/span", [](auto& h) { keep_list_by_span(h, views_of(list_strings<L>())); }); \
    register_list_keep<StdListHolder>(LEN "/lvalue/forward", [](auto& h) { keep_list_by_forward(h, list_strings<L>()); }); \
    register_list_keep<ZecapListHolder>(LEN "/lvalue/arg_take", [](auto& h) { keep_list_by_arg_take(h, list_strings<L>()); }); \
    register_list_keep<StdListHolder>(LEN "/lvalue/arg_take_strings", [](auto& h) { keep_list_by_arg_take_strings(h, list_strings<L>()); }); \
    register_list_keep<StdListHolder>(LEN "/rvalue/by_value", [](auto& h) { keep_list_by_value(h, make_list<L>()); });   \
    register_list_keep<StdListHolder>(LEN "/rvalue/span", [](auto& h) { keep_list_by_span(h, views_of(make_list<L>())); }); \
    register_list_keep<StdListHolder>(LEN "/rvalue/forward", [](auto& h) { keep_list_by_forward(h, make_list<L>()); });  \
    register_list_keep<ZecapListHolder>(LEN "/rvalue/arg_take", [](auto& h) { keep_list_by_arg_take(h, make_list<L>()); }); \
    register_list_keep<StdListHolder>(LEN "/rvalue/arg_take_strings", [](auto& h) { keep_list_by_arg_take_strings(h, make_list<L>()); });
// clang-format on

[[maybe_unused]] const bool registered = [] {
    BENCH_LIST_READ_CASES("short", Length::short_text, BENCH_SHORT_LIST)
    BENCH_LIST_READ_CASES("long", Length::long_text, BENCH_LONG_LIST)
    BENCH_LIST_KEEP_CASES("short", Length::short_text, BENCH_SHORT_LIST)
    BENCH_LIST_KEEP_CASES("long", Length::long_text, BENCH_LONG_LIST)
    return true;
}();

} // namespace
} // namespace bench
