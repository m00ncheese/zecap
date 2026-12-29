// Must not compile on Clang: the view outlives the temporary std::string behind it.
// Caught by ZECAP_LIFETIMEBOUND; GCC has no such check.
// only-compiler: Clang
// expected-error: object backing the pointer will be destroyed at the end of the full-expression
#include <string>
#include <string_view>
#include <zecap/string_arg.hpp>

std::string make_string();

void f() {
    zecap::StringArg t{std::string_view{make_string()}};
    static_cast<void>(t);
}
