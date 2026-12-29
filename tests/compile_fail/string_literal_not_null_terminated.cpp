// Must not compile: an array without a terminating '\0' is not a string literal, and taking
// N - 1 characters would silently cut off its last character.
// expected-error: non-'?constexpr'? function '[^']*string_literal_is_not_null_terminated
#include <zecap/string_literal.hpp>

static constexpr char ticker[4] = {'A', 'A', 'P', 'L'};

void f() {
    [[maybe_unused]] zecap::StringLiteral literal{ticker};
}
