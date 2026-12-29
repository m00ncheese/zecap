// Must not compile on Clang: the returned view refers to a local that dies on return.
// Caught by ZECAP_LIFETIMEBOUND; GCC has no such check.
// only-compiler: Clang
// expected-error: address of stack memory associated with local variable 's' returned
#include <string>
#include <string_view>
#include <zecap/string_arg.hpp>

zecap::StringArg f() {
    std::string s = "AAPL";
    return zecap::StringArg{std::string_view{s}};
}
