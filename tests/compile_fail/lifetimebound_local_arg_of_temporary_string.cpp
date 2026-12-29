// Must not compile on Clang: a StringArg kept in a local refers to a temporary std::string
// that dies at the end of the line. StringArg is only for parameters.
// Caught by ZECAP_LIFETIMEBOUND; GCC has no such check.
// only-compiler: Clang
// expected-error: temporary whose address is used as value of local variable 'arg' will be destroyed
#include <string>
#include <zecap/string_arg.hpp>

std::string make_string();

void f() {
    zecap::StringArg arg{make_string()};
    static_cast<void>(arg);
}
