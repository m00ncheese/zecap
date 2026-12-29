// Must not compile on Clang: the returned view refers to a local buffer that dies on return.
// Caught by ZECAP_LIFETIMEBOUND; GCC has no such check.
// only-compiler: Clang
// expected-error: address of stack memory associated with local variable 'buf' returned
#include <zecap/string_arg.hpp>

zecap::StringArg f() {
    char buf[8] = "AAPL";
    return zecap::StringArg{buf};
}
