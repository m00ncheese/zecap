// A function that only reads the string: what each way of writing the parameter costs when
// nothing is kept. Names: read/<length>/<source>/<style>.
//
// by_cref (const std::string&) and rc (const RcString&) force the caller to build that type
// from anything else: a literal or a view becomes a temporary std::string or RcString first.
#include "bench_common.hpp"

namespace bench {
namespace {

template <class Call>
void register_read(const std::string& name, Call call) {
    register_benchmark("read/" + name, [call](benchmark::State& state) { run_read(state, call); });
}

#define BENCH_READ_CASES(LEN, LENGTH, LITERAL)                                                                  \
    register_read(LEN "/literal/view", [] { return read_by_view(LITERAL); });                                   \
    register_read(LEN "/literal/cref", [] { return read_by_cref(LITERAL); });                                   \
    register_read(LEN "/literal/forward", [] { return read_by_forward(LITERAL); });                             \
    register_read(LEN "/literal/arg", [] { return read_by_arg(LITERAL); });                                     \
    register_read(LEN "/literal/rc", [] { return read_by_rc(LITERAL); });                                       \
    register_read(LEN "/view/view", [] { return read_by_view(text_view<LENGTH>()); });                          \
    register_read(LEN "/view/cref", [] { return read_by_cref(std::string(text_view<LENGTH>())); });             \
    register_read(LEN "/view/forward", [] { return read_by_forward(text_view<LENGTH>()); });                    \
    register_read(LEN "/view/arg", [] { return read_by_arg(text_view<LENGTH>()); });                            \
    register_read(LEN "/view/rc", [] { return read_by_rc(text_view<LENGTH>()); });                              \
    register_read(LEN "/lvalue/view", [] { return read_by_view(text_string<LENGTH>()); });                      \
    register_read(LEN "/lvalue/cref", [] { return read_by_cref(text_string<LENGTH>()); });                      \
    register_read(LEN "/lvalue/forward", [] { return read_by_forward(text_string<LENGTH>()); });                \
    register_read(LEN "/lvalue/arg", [] { return read_by_arg(text_string<LENGTH>()); });                        \
    register_read(LEN "/lvalue/rc", [] { return read_by_rc(text_string<LENGTH>()); });

[[maybe_unused]] const bool registered = [] {
    BENCH_READ_CASES("short", Length::short_text, BENCH_SHORT_LITERAL)
    BENCH_READ_CASES("long", Length::long_text, BENCH_LONG_LITERAL)
    return true;
}();

} // namespace
} // namespace bench
