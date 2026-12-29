// Tests for the StringListArg prototype (benchmarks/string_list_arg.hpp), which is not part of
// the library yet: what each kind of list reads and what take() and take_strings() keep.
#include <gtest/gtest.h>

#include <array>
#include <ranges>
#include <span>
#include <string>
#include <string_view>
#include <type_traits>
#include <utility>
#include <vector>

#include "../benchmarks/string_list_arg.hpp"
#include "support/allocation_counter.hpp"

using bench::StringListArg;
using zecap::testing::AllocationScope;

namespace {

// Longer than the small string buffer: a move keeps the same heap buffer, a copy does not.
const std::string long_a(64, 'a');
const std::string long_b(64, 'b');

using Kind = StringListArg::Kind;

// Out of line, as a real function in a .cpp file would be.
[[gnu::noinline]] Kind kind_of(StringListArg list) { return list.kind(); }
[[gnu::noinline]] std::vector<zecap::String> take(StringListArg list) { return std::move(list).take(); }
[[gnu::noinline]] std::vector<std::string> take_strings(StringListArg list) {
    return std::move(list).take_strings();
}

// The elements two ways: operator[] and for_each. Both must agree.
[[gnu::noinline]] std::vector<std::string> read(StringListArg list) {
    std::vector<std::string> by_index;
    for (std::size_t i = 0; i < list.size(); ++i) {
        by_index.emplace_back(list[i]);
    }
    std::vector<std::string> by_for_each;
    list.for_each([&](std::string_view s) { by_for_each.emplace_back(s); });
    EXPECT_EQ(by_index, by_for_each);
    return by_index;
}

std::vector<std::string> texts(const std::vector<zecap::String>& list) {
    std::vector<std::string> out;
    for (const zecap::String& s : list) {
        out.emplace_back(s.view());
    }
    return out;
}

const std::vector<std::string> aapl_msft{"AAPL", "MSFT"};

#define ZECAP_LONG "0123456789012345678901234567890123456789012345678901234567890123"

} // namespace

// Like StringArg: two words, passed in registers, move only.
static_assert(sizeof(StringListArg) == 2 * sizeof(void*));
static_assert(std::is_trivially_move_constructible_v<StringListArg>);
static_assert(std::is_trivially_destructible_v<StringListArg>);
static_assert(!std::is_copy_constructible_v<StringListArg>);
// No range-for: it would look at the kind on every element, see string_list_arg.hpp.
static_assert(!std::ranges::range<StringListArg>);

TEST(StringListArgTest, EachSourceHasItsKind) {
    std::vector<std::string> strings = aapl_msft;
    const std::vector<std::string_view> views{"AAPL", "MSFT"};
    const std::array<std::string_view, 2> view_array{"AAPL", "MSFT"};
    const std::array<std::string, 2> string_array{"AAPL", "MSFT"};

    EXPECT_EQ(kind_of({"AAPL", "MSFT"}), Kind::args);
    EXPECT_EQ(kind_of(views), Kind::views);
    EXPECT_EQ(kind_of(view_array), Kind::views);
    EXPECT_EQ(kind_of(std::span<const std::string_view>{views}), Kind::views);
    EXPECT_EQ(kind_of(strings), Kind::strings);
    EXPECT_EQ(kind_of(std::as_const(strings)), Kind::strings);
    EXPECT_EQ(kind_of(string_array), Kind::strings);
    EXPECT_EQ(kind_of(std::move(strings)), Kind::rvalue_vector);
}

TEST(StringListArgTest, ReadsTheSameTextFromEverySource) {
    std::vector<std::string> strings = aapl_msft;
    const std::vector<std::string_view> views{"AAPL", "MSFT"};

    EXPECT_EQ(read({"AAPL", "MSFT"}), aapl_msft);
    EXPECT_EQ(read(views), aapl_msft);
    EXPECT_EQ(read(strings), aapl_msft);
    EXPECT_EQ(read(std::vector<std::string>(aapl_msft)), aapl_msft);
    EXPECT_EQ(read({}), std::vector<std::string>{});
}

TEST(StringListArgTest, TakeKeepsLiteralsAsLiterals) {
    const std::vector<zecap::String> kept = take({"AAPL", "MSFT"});
    EXPECT_EQ(texts(kept), aapl_msft);
    EXPECT_TRUE(kept[0].is_literal());
    EXPECT_TRUE(kept[1].is_literal());
}

TEST(StringListArgTest, TakeMovesTheStringsOfAnRvalueVector) {
    std::vector<std::string> strings{long_a, long_b};
    const char* buffer_a = strings[0].data();
    const char* buffer_b = strings[1].data();

    const std::vector<zecap::String> kept = take(std::move(strings));
    EXPECT_EQ(kept[0].view().data(), buffer_a);
    EXPECT_EQ(kept[1].view().data(), buffer_b);
}

TEST(StringListArgTest, TakeCopiesWhatTheCallerKeeps) {
    const std::vector<std::string> strings{long_a, long_b};
    const std::vector<zecap::String> kept = take(strings);
    EXPECT_EQ(kept[0], long_a);
    EXPECT_NE(kept[0].view().data(), strings[0].data());
    EXPECT_EQ(strings[0], long_a); // the caller's list is left alone
}

TEST(StringListArgTest, BracedListKeepsTheKindOfEachElement) {
    std::string moved = long_a;
    const std::string copied = long_b;
    const char* moved_buffer = moved.data();

    const std::vector<zecap::String> kept = take({"AAPL", copied, std::move(moved)});
    EXPECT_TRUE(kept[0].is_literal());
    EXPECT_EQ(kept[1], long_b);
    EXPECT_NE(kept[1].view().data(), copied.data());
    // A std::string&& in a braced list is moved: std::initializer_list<std::string> would copy.
    EXPECT_EQ(kept[2].view().data(), moved_buffer);
}

TEST(StringListArgTest, TakeStringsMovesAnRvalueVectorWhole) {
    std::vector<std::string> strings{long_a, long_b};
    const std::string* array = strings.data();

    const std::vector<std::string> kept = take_strings(std::move(strings));
    EXPECT_EQ(kept.data(), array);
}

TEST(StringListArgTest, TakeStringsCopiesEverythingElse) {
    const std::vector<std::string_view> views{long_a, long_b};
    EXPECT_EQ(take_strings({"AAPL", "MSFT"}), aapl_msft);
    EXPECT_EQ(take_strings(views), (std::vector<std::string>{long_a, long_b}));
}

class StringListArgAllocationTest : public ::testing::Test {
protected:
    void SetUp() override {
        if (!zecap::testing::allocations_counted) {
            GTEST_SKIP() << "allocations are not counted in this build";
        }
    }
};

TEST_F(StringListArgAllocationTest, ReadingNeverAllocates) {
    const std::vector<std::string> strings{long_a, long_b};
    const std::vector<std::string_view> views{long_a, long_b};
    AllocationScope scope;
    std::size_t total = 0;
    const auto sum = [&total](StringListArg list) {
        list.for_each([&total](std::string_view s) { total += s.size(); });
    };
    sum({"AAPL", "MSFT"});
    sum(strings);
    sum(views);
    EXPECT_EQ(scope.allocations(), 0u);
    EXPECT_EQ(total, 8u + 4 * 64u);
}

TEST_F(StringListArgAllocationTest, TakeCostsOneArrayAndTheCopiesItMustMake) {
    std::vector<std::string> strings{long_a, long_b};
    {
        AllocationScope scope;
        const auto kept = take({ZECAP_LONG, ZECAP_LONG});
        EXPECT_EQ(scope.allocations(), 1u); // the array; the literals are not copied
    }
    {
        AllocationScope scope;
        const auto kept = take(strings);
        EXPECT_EQ(scope.allocations(), 3u); // the array and two copies
    }
    {
        AllocationScope scope;
        const auto kept = take(std::move(strings));
        EXPECT_EQ(scope.allocations(), 1u); // the array; the strings are moved
    }
}

TEST_F(StringListArgAllocationTest, TakeStringsOfAnRvalueVectorAllocatesNothing) {
    std::vector<std::string> strings{long_a, long_b};
    AllocationScope scope;
    const auto kept = take_strings(std::move(strings));
    EXPECT_EQ(scope.allocations(), 0u);
}
