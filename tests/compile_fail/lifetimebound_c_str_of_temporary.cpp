// Must not compile on Clang: c_str() of a temporary std::string dies at the end of the expression.
// Caught by ZECAP_LIFETIMEBOUND; GCC has no such check.
// only-compiler: Clang
// expected-error: object backing the pointer will be destroyed at the end of the full-expression
#include <string>
#include <zecap/string_arg.hpp>

std::string make_string();

void f() {
    zecap::StringArg t{make_string().c_str()};
    static_cast<void>(t);
}
