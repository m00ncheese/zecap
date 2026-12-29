// Exact allocation counts: what each way of passing and keeping a string costs in mallocs.
// Strings are longer than the small string buffer (15 characters with libstdc++), so that a
// copy shows up as an allocation; short strings live inside the object and never allocate.
#include <gtest/gtest.h>

#include <new>
#include <string>
#include <string_view>
#include <utility>
#include <zecap/string_arg.hpp>

#include "support/allocation_counter.hpp"

using zecap::testing::AllocationScope;

// Every test here asserts on counts: skipped where they are not counted (Clang with TSan).
class AllocationTest : public ::testing::Test {
protected:
    void SetUp() override {
        if (!zecap::testing::allocations_counted) {
            GTEST_SKIP() << "allocations are not counted in this build";
        }
    }
};
class AllocationCounterTest : public AllocationTest {};

namespace {

const std::string long_text(64, 'x');
const std::string other_long_text(64, 'y');

// Out of line, as a real setter in a .cpp file would be.
[[gnu::noinline]] zecap::String take(zecap::StringArg arg) { return std::move(arg).take(); }
[[gnu::noinline]] std::size_t read(zecap::StringArg arg) { return arg.size(); }
[[gnu::noinline]] zecap::String layer3(zecap::StringArg arg) { return std::move(arg).take(); }
[[gnu::noinline]] zecap::String layer2(zecap::StringArg arg) { return layer3(std::move(arg)); }
[[gnu::noinline]] zecap::String layer1(zecap::StringArg arg) { return layer2(std::move(arg)); }

#define ZECAP_LONG_LITERAL "0123456789012345678901234567890123456789012345678901234567890123"

} // namespace

TEST_F(AllocationCounterTest, CountsAllocations) {
    AllocationScope scope;
    std::string s(long_text); // one allocation for a long string
    EXPECT_EQ(scope.allocations(), 1u);
}

TEST_F(AllocationTest, ReadingNeverAllocates) {
    std::string string = long_text;
    AllocationScope scope;

    read(ZECAP_LONG_LITERAL);
    read(std::string_view{long_text});
    read(string);
    read(std::move(string));

    EXPECT_EQ(scope.allocations(), 0u);
}

TEST_F(AllocationTest, TakeLiteralAllocatesNothing) {
    AllocationScope scope;
    zecap::String kept = take(ZECAP_LONG_LITERAL);
    EXPECT_EQ(scope.allocations(), 0u);
}

TEST_F(AllocationTest, TakeRvalueStdStringAllocatesNothing) {
    std::string source = long_text;
    AllocationScope scope;
    zecap::String kept = take(std::move(source));
    EXPECT_EQ(scope.allocations(), 0u);
}

TEST_F(AllocationTest, TakeViewOrLvalueAllocatesOnce) {
    {
        AllocationScope scope;
        zecap::String kept = take(std::string_view{long_text});
        EXPECT_EQ(scope.allocations(), 1u);
    }
    {
        AllocationScope scope;
        zecap::String kept = take(long_text);
        EXPECT_EQ(scope.allocations(), 1u);
    }
}

TEST_F(AllocationTest, ShortStringsNeverAllocate) {
    // Up to 15 characters, std::string keeps the text inside the object.
    std::string ticker = "AAPL";
    AllocationScope scope;

    zecap::String from_view = take(std::string_view{"MSFT"});
    zecap::String from_lvalue = take(ticker);

    EXPECT_EQ(scope.allocations(), 0u);
}

TEST_F(AllocationTest, ThroughThreeLayersNothingIsCopied) {
    std::string source = long_text;
    AllocationScope scope;

    zecap::String literal = layer1(ZECAP_LONG_LITERAL);
    zecap::String moved = layer1(std::move(source));

    EXPECT_EQ(scope.allocations(), 0u);
}

TEST_F(AllocationTest, AssignReusesTheFieldBuffer) {
    zecap::String field{std::string(long_text)};
    AllocationScope scope;

    field.assign(std::string_view{other_long_text});
    field.assign(long_text);
    field.assign(std::string_view{other_long_text});

    EXPECT_EQ(scope.allocations(), 0u);
}

TEST_F(AllocationTest, AssignTakesTheBufferOfAStdStringRvalue) {
    // Into an owned field and into a literal one: the caller's buffer itself, no allocation.
    zecap::String owned_field{std::string(long_text)};
    zecap::String literal_field = "AAPL";
    std::string first = other_long_text;
    std::string second = other_long_text;
    const char* first_buffer = first.data();
    const char* second_buffer = second.data();
    AllocationScope scope;

    owned_field.assign(std::move(first));
    literal_field.assign(std::move(second));

    EXPECT_EQ(scope.allocations(), 0u);
    EXPECT_EQ(owned_field.view().data(), first_buffer);
    EXPECT_EQ(literal_field.view().data(), second_buffer);
    EXPECT_FALSE(literal_field.is_literal());
    EXPECT_EQ(literal_field, other_long_text);
}

TEST_F(AllocationTest, TakeIntoTheFieldAllocatesEveryTime) {
    // The same updates as above through take(): a new buffer each time.
    zecap::String field{std::string(long_text)};
    AllocationScope scope;

    field = take(std::string_view{other_long_text});
    field = take(long_text);
    field = take(std::string_view{other_long_text});

    EXPECT_EQ(scope.allocations(), 3u);
}

TEST_F(AllocationTest, AssignIntoALiteralFieldAllocatesOnce) {
    zecap::String field = "AAPL"; // no buffer of its own yet
    AllocationScope scope;

    field.assign(std::string_view{long_text});
    field.assign(std::string_view{other_long_text});

    EXPECT_EQ(scope.allocations(), 1u);
}

TEST_F(AllocationTest, AssignIntoAnEmptyStringBuildsInPlace) {
    // A default String is an empty literal: the first assign() builds its std::string in place,
    // so a short text allocates nothing and a long one once, from a view or a std::string.
    const std::string short_text = "AAPL";
    zecap::String short_from_view;
    zecap::String short_from_string;
    zecap::String long_from_view;
    zecap::String long_from_string;
    AllocationScope scope;

    short_from_view.assign(std::string_view{short_text});
    short_from_string.assign(short_text);
    EXPECT_EQ(scope.allocations(), 0u);
    long_from_view.assign(std::string_view{long_text});
    long_from_string.assign(long_text);
    EXPECT_EQ(scope.allocations(), 2u);

    for (const zecap::String* field : {&short_from_view, &short_from_string, &long_from_view, &long_from_string}) {
        EXPECT_FALSE(field->is_literal());
    }
    EXPECT_EQ(short_from_view, short_text);
    EXPECT_EQ(short_from_string, short_text);
    EXPECT_EQ(long_from_view, long_text);
    EXPECT_EQ(long_from_string, long_text);
    EXPECT_NE(long_from_string.view().data(), long_text.data());
}

TEST_F(AllocationTest, AssignIntoALiteralKeepsItWhenAllocationFails) {
    // The std::string is built in place of the literal: if that throws, the literal stays.
    zecap::String from_view = "AAPL";
    zecap::String from_string = "MSFT";
    bool view_threw = false;
    bool string_threw = false;
    {
        zecap::testing::AllocationFailure failure;
        try {
            from_view.assign(std::string_view{long_text});
        } catch (const std::bad_alloc&) {
            view_threw = true;
        }
        try {
            from_string.assign(long_text);
        } catch (const std::bad_alloc&) {
            string_threw = true;
        }
    }

    EXPECT_TRUE(view_threw);
    EXPECT_TRUE(string_threw);
    EXPECT_TRUE(from_view.is_literal());
    EXPECT_TRUE(from_string.is_literal());
    EXPECT_EQ(from_view, "AAPL");
    EXPECT_EQ(from_string, "MSFT");
}

TEST_F(AllocationTest, CopyingAStringCostsWhatItOwns) {
    zecap::String literal = ZECAP_LONG_LITERAL;
    zecap::String owned{std::string(long_text)};
    AllocationScope scope;

    zecap::String literal_copy = literal;
    EXPECT_EQ(scope.allocations(), 0u);

    zecap::String owned_copy = owned;
    EXPECT_EQ(scope.allocations(), 1u);
}
