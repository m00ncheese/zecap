// layers: the string passes through three functions, and the last one keeps it.
// Names: layers/<scenario>/<length>/<source>/<style>, as in bench_keep.cpp.
//
// rc_move passes std::move(s) on at every layer, rc_copy passes s on: in model B a copy is an
// atomic increment and, when the copy dies, an atomic decrement.
#include "bench_common.hpp"

namespace bench {
namespace {

#define BENCH_LAYERS_CASES(LEN, LENGTH, LITERAL)                                                                  \
    register_keep<StdHolder>("layers", LEN "/literal/by_value", [](StdHolder& h) { layers_by_value(h, LITERAL); }); \
    register_keep<StdHolder>("layers", LEN "/literal/by_view", [](StdHolder& h) { layers_by_view(h, LITERAL); });   \
    register_keep<StdHolder>("layers", LEN "/literal/forward", [](StdHolder& h) { layers_by_forward(h, LITERAL); }); \
    register_keep<ZecapHolder>("layers", LEN "/literal/arg_take",                                                 \
                               [](ZecapHolder& h) { layers_by_arg_take(h, LITERAL); });                           \
    register_keep<ZecapHolder>("layers", LEN "/literal/arg_assign",                                               \
                               [](ZecapHolder& h) { layers_by_arg_assign(h, LITERAL); });                         \
    register_keep<RcHolder>("layers", LEN "/literal/rc_move", [](RcHolder& h) { layers_by_rc_move(h, LITERAL); }); \
    register_keep<RcHolder>("layers", LEN "/literal/rc_copy", [](RcHolder& h) { layers_by_rc_copy(h, LITERAL); }); \
                                                                                                                  \
    register_keep<StdHolder>("layers", LEN "/view/by_value",                                                      \
                             [](StdHolder& h) { layers_by_value(h, std::string(text_view<LENGTH>())); });         \
    register_keep<StdHolder>("layers", LEN "/view/by_view", [](StdHolder& h) { layers_by_view(h, text_view<LENGTH>()); }); \
    register_keep<StdHolder>("layers", LEN "/view/forward",                                                       \
                             [](StdHolder& h) { layers_by_forward(h, text_view<LENGTH>()); });                    \
    register_keep<ZecapHolder>("layers", LEN "/view/arg_take",                                                    \
                               [](ZecapHolder& h) { layers_by_arg_take(h, text_view<LENGTH>()); });               \
    register_keep<ZecapHolder>("layers", LEN "/view/arg_assign",                                                  \
                               [](ZecapHolder& h) { layers_by_arg_assign(h, text_view<LENGTH>()); });             \
    register_keep<RcHolder>("layers", LEN "/view/rc_move", [](RcHolder& h) { layers_by_rc_move(h, text_view<LENGTH>()); }); \
    register_keep<RcHolder>("layers", LEN "/view/rc_copy", [](RcHolder& h) { layers_by_rc_copy(h, text_view<LENGTH>()); }); \
                                                                                                                  \
    register_keep<StdHolder>("layers", LEN "/lvalue/by_value",                                                    \
                             [](StdHolder& h) { layers_by_value(h, text_string<LENGTH>()); });                    \
    register_keep<StdHolder>("layers", LEN "/lvalue/by_view",                                                     \
                             [](StdHolder& h) { layers_by_view(h, text_string<LENGTH>()); });                     \
    register_keep<StdHolder>("layers", LEN "/lvalue/forward",                                                     \
                             [](StdHolder& h) { layers_by_forward(h, text_string<LENGTH>()); });                  \
    register_keep<ZecapHolder>("layers", LEN "/lvalue/arg_take",                                                  \
                               [](ZecapHolder& h) { layers_by_arg_take(h, text_string<LENGTH>()); });             \
    register_keep<ZecapHolder>("layers", LEN "/lvalue/arg_assign",                                                \
                               [](ZecapHolder& h) { layers_by_arg_assign(h, text_string<LENGTH>()); });           \
    register_keep<RcHolder>("layers", LEN "/lvalue/rc_move",                                                      \
                            [](RcHolder& h) { layers_by_rc_move(h, text_string<LENGTH>()); });                    \
    register_keep<RcHolder>("layers", LEN "/lvalue/rc_copy",                                                      \
                            [](RcHolder& h) { layers_by_rc_copy(h, text_string<LENGTH>()); });                    \
                                                                                                                  \
    register_keep<StdHolder>("layers", LEN "/rvalue/by_value",                                                    \
                             [](StdHolder& h) { layers_by_value(h, std::string(text_view<LENGTH>())); });         \
    register_keep<StdHolder>("layers", LEN "/rvalue/by_view",                                                     \
                             [](StdHolder& h) { layers_by_view(h, std::string(text_view<LENGTH>())); });          \
    register_keep<StdHolder>("layers", LEN "/rvalue/forward",                                                     \
                             [](StdHolder& h) { layers_by_forward(h, std::string(text_view<LENGTH>())); });       \
    register_keep<ZecapHolder>("layers", LEN "/rvalue/arg_take",                                                  \
                               [](ZecapHolder& h) { layers_by_arg_take(h, std::string(text_view<LENGTH>())); });  \
    register_keep<ZecapHolder>("layers", LEN "/rvalue/arg_assign",                                                \
                               [](ZecapHolder& h) { layers_by_arg_assign(h, std::string(text_view<LENGTH>())); }); \
    register_keep<RcHolder>("layers", LEN "/rvalue/rc_move",                                                      \
                            [](RcHolder& h) { layers_by_rc_move(h, std::string(text_view<LENGTH>())); });         \
    register_keep<RcHolder>("layers", LEN "/rvalue/rc_copy",                                                      \
                            [](RcHolder& h) { layers_by_rc_copy(h, std::string(text_view<LENGTH>())); });

[[maybe_unused]] const bool registered = [] {
    BENCH_LAYERS_CASES("short", Length::short_text, BENCH_SHORT_LITERAL)
    BENCH_LAYERS_CASES("long", Length::long_text, BENCH_LONG_LITERAL)
    return true;
}();

} // namespace
} // namespace bench
