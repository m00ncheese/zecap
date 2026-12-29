// Must not compile: a `const char (&)[N]` parameter may refer to a local array of the caller,
// so inside the function it is not known to be a literal.
// expected-error: call to consteval function '[^']*StringArg::StringArg<
#include <zecap/string_arg.hpp>

void f(const char (&s)[5]) {
    [[maybe_unused]] zecap::StringArg t(s);
}
