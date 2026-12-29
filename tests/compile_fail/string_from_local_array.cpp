// Must not compile: a local array lives on the stack, so a String must not keep it as a literal.
// expected-error: call to consteval function '[^']*zecap::String(::String<|\()
#include <zecap/string.hpp>

void f() {
    const char local[] = "AAPL";
    [[maybe_unused]] zecap::String s = local;
}
