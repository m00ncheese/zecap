// Must not compile: a local array lives on the stack, so it must not become a StringLiteral.
// expected-error: call to consteval function '[^']*StringLiteral::StringLiteral<
#include <zecap/string_literal.hpp>

void f() {
    const char local[] = "AAPL";
    [[maybe_unused]] zecap::StringLiteral t(local);
}
