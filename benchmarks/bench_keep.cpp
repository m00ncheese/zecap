// keep: a function that keeps the string it is given, for every way of
// writing the parameter and every kind of string the caller has.
//
// Names: keep/<scenario>/<length>/<source>/<style>
//   scenario: overwrite (a field updated again and again) or fresh (a new object each time)
//   length:   short (4 characters, fits std::string's inline buffer) or long (66 characters)
//   source:   literal, view (a string_view into a message), lvalue (a const std::string&),
//             rvalue (a temporary std::string, built from the message each iteration)
//   style:    how the function's parameter is written, see sinks.hpp
// Compare styles within one source: the sources differ in what the caller does before the call.
#include "bench_common.hpp"

namespace bench {
namespace {

// The call each style needs for each source, as a caller would write it.
#define BENCH_KEEP_CASES(LEN, LENGTH, LITERAL)                                                                   \
    register_keep<StdHolder>("keep", LEN "/literal/by_value", [](StdHolder& h) { keep_by_value(h, LITERAL); });    \
    register_keep<StdHolder>("keep", LEN "/literal/by_view", [](StdHolder& h) { keep_by_view(h, LITERAL); });      \
    register_keep<StdHolder>("keep", LEN "/literal/overloads", [](StdHolder& h) { keep_by_overload(h, LITERAL); }); \
    register_keep<StdHolder>("keep", LEN "/literal/forward", [](StdHolder& h) { keep_by_forward(h, LITERAL); });   \
    register_keep<ZecapHolder>("keep", LEN "/literal/arg_take", [](ZecapHolder& h) { keep_by_arg_take(h, LITERAL); }); \
    register_keep<ZecapHolder>("keep", LEN "/literal/arg_assign",                                                \
                               [](ZecapHolder& h) { keep_by_arg_assign(h, LITERAL); });                          \
    register_keep<RcHolder>("keep", LEN "/literal/rc", [](RcHolder& h) { keep_by_rc(h, LITERAL); });              \
                                                                                                                 \
    register_keep<StdHolder>("keep", LEN "/view/by_value",                                                       \
                             [](StdHolder& h) { keep_by_value(h, std::string(text_view<LENGTH>())); });          \
    register_keep<StdHolder>("keep", LEN "/view/by_view", [](StdHolder& h) { keep_by_view(h, text_view<LENGTH>()); }); \
    register_keep<StdHolder>("keep", LEN "/view/overloads",                                                      \
                             [](StdHolder& h) { keep_by_overload(h, text_view<LENGTH>()); });                    \
    register_keep<StdHolder>("keep", LEN "/view/forward", [](StdHolder& h) { keep_by_forward(h, text_view<LENGTH>()); }); \
    register_keep<ZecapHolder>("keep", LEN "/view/arg_take",                                                     \
                               [](ZecapHolder& h) { keep_by_arg_take(h, text_view<LENGTH>()); });                \
    register_keep<ZecapHolder>("keep", LEN "/view/arg_assign",                                                   \
                               [](ZecapHolder& h) { keep_by_arg_assign(h, text_view<LENGTH>()); });              \
    register_keep<RcHolder>("keep", LEN "/view/rc", [](RcHolder& h) { keep_by_rc(h, text_view<LENGTH>()); });     \
                                                                                                                 \
    register_keep<StdHolder>("keep", LEN "/lvalue/by_value", [](StdHolder& h) { keep_by_value(h, text_string<LENGTH>()); }); \
    register_keep<StdHolder>("keep", LEN "/lvalue/by_view", [](StdHolder& h) { keep_by_view(h, text_string<LENGTH>()); }); \
    register_keep<StdHolder>("keep", LEN "/lvalue/overloads",                                                    \
                             [](StdHolder& h) { keep_by_overload(h, text_string<LENGTH>()); });                  \
    register_keep<StdHolder>("keep", LEN "/lvalue/forward",                                                      \
                             [](StdHolder& h) { keep_by_forward(h, text_string<LENGTH>()); });                   \
    register_keep<ZecapHolder>("keep", LEN "/lvalue/arg_take",                                                   \
                               [](ZecapHolder& h) { keep_by_arg_take(h, text_string<LENGTH>()); });              \
    register_keep<ZecapHolder>("keep", LEN "/lvalue/arg_assign",                                                 \
                               [](ZecapHolder& h) { keep_by_arg_assign(h, text_string<LENGTH>()); });            \
    register_keep<RcHolder>("keep", LEN "/lvalue/rc", [](RcHolder& h) { keep_by_rc(h, text_string<LENGTH>()); });  \
                                                                                                                 \
    register_keep<StdHolder>("keep", LEN "/rvalue/by_value",                                                     \
                             [](StdHolder& h) { keep_by_value(h, std::string(text_view<LENGTH>())); });          \
    register_keep<StdHolder>("keep", LEN "/rvalue/by_view",                                                      \
                             [](StdHolder& h) { keep_by_view(h, std::string(text_view<LENGTH>())); });           \
    register_keep<StdHolder>("keep", LEN "/rvalue/overloads",                                                    \
                             [](StdHolder& h) { keep_by_overload(h, std::string(text_view<LENGTH>())); });       \
    register_keep<StdHolder>("keep", LEN "/rvalue/forward",                                                      \
                             [](StdHolder& h) { keep_by_forward(h, std::string(text_view<LENGTH>())); });        \
    register_keep<ZecapHolder>("keep", LEN "/rvalue/arg_take",                                                   \
                               [](ZecapHolder& h) { keep_by_arg_take(h, std::string(text_view<LENGTH>())); });   \
    register_keep<ZecapHolder>("keep", LEN "/rvalue/arg_assign",                                                 \
                               [](ZecapHolder& h) { keep_by_arg_assign(h, std::string(text_view<LENGTH>())); }); \
    register_keep<RcHolder>("keep", LEN "/rvalue/rc", [](RcHolder& h) { keep_by_rc(h, std::string(text_view<LENGTH>())); });

[[maybe_unused]] const bool registered = [] {
    BENCH_KEEP_CASES("short", Length::short_text, BENCH_SHORT_LITERAL)
    BENCH_KEEP_CASES("long", Length::long_text, BENCH_LONG_LITERAL)
    return true;
}();

} // namespace
} // namespace bench
