#pragma once

#include <cstddef>
#include <string_view>

namespace zecap {

namespace detail {
// Not constexpr on purpose: calling it from a consteval constructor is a compile error,
// and its name is what the error message shows.
void string_literal_is_not_null_terminated();
} // namespace detail

// Text known at compile time to be a string literal, so its storage lives for the whole program.
// For signatures that accept only a literal, such as metric or field names.
//
// Only a constant array can create one: a local `const char s[] = "..."` is a compile error
// (consteval), and so is an array without the terminating '\0', whose last character
// would otherwise be cut off as if it were the terminator.
class StringLiteral {
public:
    template <std::size_t N>
    consteval StringLiteral(const char (&s)[N]) noexcept
        : data_(s, N - 1) {
        if (s[N - 1] != '\0') {
            detail::string_literal_is_not_null_terminated();
        }
    }

    constexpr std::string_view view() const noexcept { return data_; }
    constexpr std::size_t size() const noexcept { return data_.size(); }
    constexpr bool empty() const noexcept { return data_.empty(); }

    // Safe to convert implicitly: the text lives for the whole program.
    constexpr operator std::string_view() const noexcept { return data_; }

private:
    std::string_view data_;
};

} // namespace zecap
