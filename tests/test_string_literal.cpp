#include <gtest/gtest.h>

#include <string>
#include <string_view>
#include <type_traits>
#include <zecap/string_literal.hpp>

TEST(StringLiteralTest, ViewsTheLiteral) {
    constexpr zecap::StringLiteral literal{"AAPL"};

    static_assert(literal.view() == "AAPL");
    static_assert(literal.size() == 4);
    static_assert(!literal.empty());

    std::string_view view = literal; // implicit: the text lives for the whole program
    EXPECT_EQ(view, "AAPL");
}

TEST(StringLiteralTest, EmptyLiteral) {
    constexpr zecap::StringLiteral literal{""};
    static_assert(literal.empty());
    static_assert(literal.size() == 0);
}

TEST(StringLiteralTest, EmbeddedNulIsPartOfTheText) {
    // N - 1: only the terminator is dropped, not everything after the first '\0'.
    constexpr zecap::StringLiteral literal{"A\0B"};
    static_assert(literal.size() == 3);
}

// Only arrays can be checked to be literals. A local array is rejected too, but only by
// consteval, and an array without a terminating '\0' as well: see tests/compile_fail.
static_assert(!std::is_constructible_v<zecap::StringLiteral, const char*>,
              "StringLiteral MUST NOT be constructible from a pointer");
static_assert(!std::is_constructible_v<zecap::StringLiteral, std::string_view>,
              "StringLiteral MUST NOT be constructible from std::string_view");
static_assert(!std::is_constructible_v<zecap::StringLiteral, const std::string&>,
              "StringLiteral MUST NOT be constructible from std::string");

static_assert(std::is_trivially_copyable_v<zecap::StringLiteral>);
static_assert(sizeof(zecap::StringLiteral) == sizeof(std::string_view));
