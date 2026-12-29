// Must not compile: a local array lives on the stack, so a view of it must not pass for a literal.
// expected-error: call to consteval function '[^']*StringArg::StringArg<
#include <zecap/string_arg.hpp>

void f() {
    const char local[] = "AAPL";
    [[maybe_unused]] zecap::StringArg t(local);
}
