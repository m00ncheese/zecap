#include <gtest/gtest.h>

#include <string>
#include <string_view>
#include <type_traits>
#include <compare>
#include <concepts>
#include <functional>
#include <utility>
#include <zecap/string.hpp>

namespace {
// Longer than the small string buffer: a move keeps the same heap buffer, a copy does not.
const std::string long_text(64, 'x');
} // namespace

TEST(StringTest, DefaultIsAnEmptyLiteral) {
    zecap::String s;
    EXPECT_TRUE(s.empty());
    EXPECT_TRUE(s.is_literal());
}

TEST(StringTest, LiteralIsReferredToNotCopied) {
    static constexpr zecap::StringLiteral literal{"AAPL"};

    zecap::String direct = "AAPL";
    zecap::String from_literal = literal;

    EXPECT_TRUE(direct.is_literal());
    EXPECT_EQ(direct, "AAPL");
    EXPECT_TRUE(from_literal.is_literal());
    EXPECT_EQ(from_literal.view().data(), literal.view().data());
}

TEST(StringTest, TemporaryStdStringMovesIn) {
    std::string source = long_text;
    const char* buffer = source.data();

    zecap::String s{std::move(source)};

    EXPECT_FALSE(s.is_literal());
    EXPECT_EQ(s.view().data(), buffer);
    EXPECT_EQ(s, long_text);
}

TEST(StringTest, LvalueStdStringAndViewAreCopied) {
    const std::string source = long_text;

    zecap::String from_string{source};
    zecap::String from_view{std::string_view{source}};

    EXPECT_NE(from_string.view().data(), source.data());
    EXPECT_NE(from_view.view().data(), source.data());
    EXPECT_EQ(from_string, source);
    EXPECT_EQ(from_view, source);
    EXPECT_FALSE(from_view.is_literal());
}

TEST(StringTest, CharPointerIsCopiedThroughStringView) {
    // Must not be ambiguous between the std::string and the string_view constructors.
    const char* text = "AAPL";
    zecap::String s{text};
    EXPECT_FALSE(s.is_literal());
    EXPECT_EQ(s, "AAPL");
}

TEST(StringTest, CopyKeepsKind) {
    zecap::String literal = "AAPL";
    zecap::String owned{std::string(long_text)};

    zecap::String literal_copy = literal;
    zecap::String owned_copy = owned;

    EXPECT_TRUE(literal_copy.is_literal());
    EXPECT_EQ(literal_copy.view().data(), literal.view().data());
    EXPECT_FALSE(owned_copy.is_literal());
    EXPECT_NE(owned_copy.view().data(), owned.view().data());
    EXPECT_EQ(owned_copy, owned);
}

TEST(StringTest, MoveKeepsBuffer) {
    zecap::String owned{std::string(long_text)};
    const char* buffer = owned.view().data();

    zecap::String moved = std::move(owned);

    EXPECT_EQ(moved.view().data(), buffer);
}

TEST(StringTest, CopyAssignmentBetweenAllKinds) {
    zecap::String literal = "AAPL";
    zecap::String owned{std::string(long_text)};

    zecap::String target = "MSFT";
    target = owned; // literal <- owned
    EXPECT_FALSE(target.is_literal());
    EXPECT_EQ(target, long_text);

    target = literal; // owned <- literal
    EXPECT_TRUE(target.is_literal());
    EXPECT_EQ(target, "AAPL");

    target = literal; // literal <- literal
    EXPECT_EQ(target, "AAPL");

    // owned <- owned reuses the target's buffer when it is big enough.
    zecap::String big{std::string(128, 'y')};
    const char* buffer = big.view().data();
    big = owned;
    EXPECT_EQ(big.view().data(), buffer);
    EXPECT_EQ(big, long_text);

    const zecap::String& self = big;
    big = self;
    EXPECT_EQ(big, long_text);
}

TEST(StringTest, MoveAssignmentBetweenAllKinds) {
    zecap::String target = "MSFT";

    zecap::String owned{std::string(long_text)};
    const char* buffer = owned.view().data();
    target = std::move(owned); // literal <- owned
    EXPECT_EQ(target.view().data(), buffer);

    target = zecap::String("AAPL"); // owned <- literal
    EXPECT_TRUE(target.is_literal());
    EXPECT_EQ(target, "AAPL");

    zecap::String other_owned{std::string(long_text)};
    zecap::String owned_target{std::string("short")};
    owned_target = std::move(other_owned); // owned <- owned
    EXPECT_EQ(owned_target, long_text);
}

TEST(StringTest, ComparesWithAnyText) {
    zecap::String s = "AAPL";
    zecap::String owned{std::string("AAPL")};
    std::string std_string = "AAPL";

    EXPECT_EQ(s, owned); // a literal and an owned string with the same text are equal
    EXPECT_EQ(s, std_string);
    EXPECT_EQ(std_string, s);
    EXPECT_EQ("AAPL", s);
    EXPECT_EQ(s, std::string_view{"AAPL"});
    EXPECT_NE(s, "MSFT");
    EXPECT_LT(s, zecap::String("MSFT"));
    EXPECT_GT(zecap::String("MSFT"), s);
}

// Comparisons outside gtest macros: gtest headers are system headers, and inside its macros
// compiler warnings about ambiguous comparisons are silenced. These are checked by the concepts
// the standard library itself uses, such as in std::equal_to<> and std::ranges::sort.
static_assert(std::equality_comparable<zecap::String>);
static_assert(std::totally_ordered<zecap::String>);
static_assert(std::three_way_comparable<zecap::String>);
static_assert(std::equality_comparable_with<zecap::String, std::string_view>);
static_assert(std::totally_ordered_with<zecap::String, std::string_view>);
// Not equality_comparable_with<String, std::string>: that concept also wants a common reference
// type, and String and std::string have none (both convert to string_view, a third type).
// Comparing them works, which is what matters:
static_assert(std::is_invocable_r_v<bool, std::equal_to<>, const zecap::String&, const std::string&>);
static_assert(std::is_invocable_r_v<bool, std::equal_to<>, const zecap::String&, const zecap::String&>);
static_assert(std::is_invocable_r_v<bool, std::equal_to<>, const zecap::String&, const char (&)[5]>);
static_assert(std::is_invocable_r_v<bool, std::equal_to<>, const char (&)[5], const zecap::String&>);
static_assert(std::is_invocable_r_v<bool, std::less<>, const zecap::String&, const zecap::String&>);

namespace {
// Plain comparisons in our own code, where -Werror sees every warning.
[[maybe_unused]] bool compare_everything(const zecap::String& a, const zecap::String& b, const std::string& s) {
    return a == b && a != b && a < b && (a <=> b) == 0 && a == "AAPL" && "AAPL" == a && a == s &&
           s == a && a == std::string_view{"AAPL"} && a != "MSFT";
}
} // namespace

static_assert(std::is_nothrow_move_constructible_v<zecap::String>);
static_assert(std::is_nothrow_move_assignable_v<zecap::String>);
static_assert(std::is_nothrow_constructible_v<zecap::String, std::string&&>);
// A union of a string_view and a std::string, plus the flag: 40 bytes with libstdc++ on x86_64.
static_assert(sizeof(zecap::String) <= sizeof(std::string) + alignof(std::string));
