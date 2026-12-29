#include <gtest/gtest.h>

#include <memory_resource>
#include <string>
#include <string_view>
#include <type_traits>
#include <utility>
#include <vector>
#include <zecap/string_arg.hpp>

using zecap::StringArg;
using Kind = zecap::StringArg::Kind;

namespace {

// StringArg is only a parameter, so the tests see it the way a callee does.
Kind kind_of(StringArg arg) { return arg.kind(); }
std::string text_of(StringArg arg) { return std::string(arg.view()); }
zecap::String take(StringArg arg) { return std::move(arg).take(); }

// Three layers, each passing the argument on.
zecap::String layer3(StringArg arg) { return std::move(arg).take(); }
zecap::String layer2(StringArg arg) { return layer3(std::move(arg)); }
zecap::String layer1(StringArg arg) { return layer2(std::move(arg)); }

// Longer than the small string buffer: a move keeps the same heap buffer, a copy does not.
const std::string long_text(64, 'x');

} // namespace

TEST(StringArgTest, KindFollowsWhatWasPassed) {
    static constexpr zecap::StringLiteral literal{"AAPL"};
    char buffer[] = "AAPL";
    const char* const_pointer = "AAPL";
    char* pointer = buffer;
    std::string string = "AAPL";
    const std::string const_string = "AAPL";
    std::pmr::string pmr_string = "AAPL";
    zecap::String literal_string = "AAPL";
    zecap::String owned_string{std::string("AAPL")};

    EXPECT_EQ(kind_of("AAPL"), Kind::literal);
    EXPECT_EQ(kind_of(literal), Kind::literal);
    EXPECT_EQ(kind_of(buffer), Kind::view);
    EXPECT_EQ(kind_of(const_pointer), Kind::view);
    EXPECT_EQ(kind_of(pointer), Kind::view);
    EXPECT_EQ(kind_of(std::string_view{string}), Kind::view);
    EXPECT_EQ(kind_of(pmr_string), Kind::view);
    EXPECT_EQ(kind_of(string), Kind::string);
    EXPECT_EQ(kind_of(const_string), Kind::string);
    EXPECT_EQ(kind_of(std::move(const_string)), Kind::string); // const&& cannot be moved from
    EXPECT_EQ(kind_of(std::string("AAPL")), Kind::rvalue_string);
    EXPECT_EQ(kind_of(std::move(string)), Kind::rvalue_string);
    EXPECT_EQ(kind_of(literal_string), Kind::literal);
    EXPECT_EQ(kind_of(std::move(literal_string)), Kind::literal);
    EXPECT_EQ(kind_of(owned_string), Kind::string);
    EXPECT_EQ(kind_of(std::move(owned_string)), Kind::rvalue_string);
}

TEST(StringArgTest, ViewsTheTextOfEveryKind) {
    std::string string = "AAPL";
    zecap::String owned_string{std::string("AAPL")};

    EXPECT_EQ(text_of("AAPL"), "AAPL");
    EXPECT_EQ(text_of(std::string_view{"AAPL"}), "AAPL");
    EXPECT_EQ(text_of(string), "AAPL");
    EXPECT_EQ(text_of(std::string("AAPL")), "AAPL");
    EXPECT_EQ(text_of(owned_string), "AAPL");
    EXPECT_EQ(text_of(""), "");
}

TEST(StringArgTest, MutableBufferIsViewedUpToTheFirstNul) {
    char partly_filled[16] = "AB";
    char no_terminator[3] = {'a', 'b', 'c'};

    EXPECT_EQ(text_of(partly_filled), "AB");
    EXPECT_EQ(text_of(no_terminator), "abc"); // whole buffer, no read past its end
}

TEST(StringArgTest, NullPointerVariableIsEmpty) {
    const char* null = nullptr;
    EXPECT_EQ(text_of(null), "");
}

TEST(StringArgTest, TakeLiteralRefersToTheLiteral) {
    static constexpr zecap::StringLiteral literal{"AAPL"};

    zecap::String kept = take(literal);

    EXPECT_TRUE(kept.is_literal());
    EXPECT_EQ(kept.view().data(), literal.view().data());
}

TEST(StringArgTest, TakeRvalueStdStringMovesIt) {
    std::string source = long_text;
    const char* buffer = source.data();

    zecap::String kept = take(std::move(source));

    EXPECT_FALSE(kept.is_literal());
    EXPECT_EQ(kept.view().data(), buffer);
    EXPECT_EQ(kept, long_text);
}

TEST(StringArgTest, TakeLvalueStdStringCopiesIt) {
    std::string source = long_text;

    zecap::String kept = take(source);

    EXPECT_NE(kept.view().data(), source.data());
    EXPECT_EQ(kept, long_text);
    EXPECT_EQ(source, long_text); // the caller's string is untouched
}

TEST(StringArgTest, TakeViewCopiesIt) {
    std::pmr::string pmr_source{long_text};

    zecap::String from_view = take(std::string_view{long_text});
    zecap::String from_pmr = take(pmr_source);

    EXPECT_NE(from_view.view().data(), long_text.data());
    EXPECT_EQ(from_view, long_text);
    EXPECT_EQ(from_pmr, long_text);
}

TEST(StringArgTest, TakeStringKeepsItsKind) {
    zecap::String literal = "AAPL";
    zecap::String owned{std::string(long_text)};
    const char* owned_buffer = owned.view().data();

    zecap::String literal_kept = take(literal);
    zecap::String owned_copied = take(owned);
    zecap::String owned_moved = take(std::move(owned));

    EXPECT_TRUE(literal_kept.is_literal());
    EXPECT_EQ(literal_kept.view().data(), literal.view().data());
    EXPECT_NE(owned_copied.view().data(), owned_buffer);
    EXPECT_EQ(owned_copied, long_text);
    EXPECT_EQ(owned_moved.view().data(), owned_buffer);
}

TEST(StringArgTest, ThroughThreeLayersNothingIsCopied) {
    std::string source = long_text;
    const char* buffer = source.data();

    zecap::String literal = layer1("AAPL");
    zecap::String moved = layer1(std::move(source));

    EXPECT_TRUE(literal.is_literal());
    EXPECT_EQ(literal, "AAPL");
    EXPECT_EQ(moved.view().data(), buffer);
}

// --- assign: keep a new value in the buffer the field already has ---------------------------

namespace {

// A field overwritten on every message, the case assign() is for.
class Order {
public:
    void set_client_id(StringArg id) { client_id_.assign(std::move(id)); }
    const zecap::String& client_id() const { return client_id_; }

private:
    zecap::String client_id_;
};

// Same length as long_text, different text: fits the buffer long_text left behind.
const std::string other_long_text(64, 'y');

} // namespace

TEST(StringArgAssignTest, ViewAndLvalueStringReuseTheFieldBuffer) {
    zecap::String field{std::string(long_text)};
    const char* buffer = field.view().data();

    field.assign(std::string_view{other_long_text});
    EXPECT_EQ(field.view().data(), buffer);
    EXPECT_EQ(field, other_long_text);

    field.assign(long_text); // const std::string&
    EXPECT_EQ(field.view().data(), buffer);
    EXPECT_EQ(field, long_text);
}

TEST(StringArgAssignTest, RepeatedUpdatesKeepOneBuffer) {
    Order order;
    order.set_client_id(std::string_view{long_text}); // the first one allocates
    const char* buffer = order.client_id().view().data();

    for (const std::string& next : {other_long_text, long_text, other_long_text}) {
        order.set_client_id(std::string_view{next});
        EXPECT_EQ(order.client_id().view().data(), buffer);
        EXPECT_EQ(order.client_id(), next);
    }
}

TEST(StringArgAssignTest, LongerTextGrowsTheBuffer) {
    zecap::String field{std::string("short")};
    const std::string longer(200, 'z');

    field.assign(std::string_view{longer});

    EXPECT_EQ(field, longer);
}

TEST(StringArgAssignTest, LiteralIsReferredTo) {
    static constexpr zecap::StringLiteral literal{"AAPL"};
    zecap::String field{std::string(long_text)};

    field.assign(literal);

    EXPECT_TRUE(field.is_literal());
    EXPECT_EQ(field.view().data(), literal.view().data());
}

TEST(StringArgAssignTest, RvalueStdStringTakesTheCallersBuffer) {
    zecap::String field{std::string(long_text)};
    std::string source = other_long_text;
    const char* source_buffer = source.data();

    field.assign(std::move(source));

    EXPECT_EQ(field.view().data(), source_buffer);
    EXPECT_EQ(field, other_long_text);
}

TEST(StringArgAssignTest, IntoLiteralCopies) {
    zecap::String field = "AAPL"; // no buffer of its own to reuse

    field.assign(std::string_view{long_text});

    EXPECT_FALSE(field.is_literal());
    EXPECT_NE(field.view().data(), long_text.data());
    EXPECT_EQ(field, long_text);
}

TEST(StringArgAssignTest, FromItselfAndFromItsOwnText) {
    zecap::String field{std::string(long_text)};

    field.assign(field); // const String&
    EXPECT_EQ(field, long_text);

    field.assign(std::move(field)); // String&&: moves out and back
    EXPECT_EQ(field, long_text);

    // A view into the field's own buffer: the source and the target overlap.
    field.assign(field.view().substr(10, 20));
    EXPECT_EQ(field, long_text.substr(10, 20));

    zecap::String literal = "AAPL";
    literal.assign(literal);
    EXPECT_TRUE(literal.is_literal());
    EXPECT_EQ(literal, "AAPL");
}

// --- Types derived from std::string, and types that only look like strings -----------------

namespace {

// Derived from std::string, with its own state next to the inherited text.
struct TaggedString : std::string {
    using std::string::string;
    int tag = 42;
};

// Converts to string_view, like many small-string types: one user-defined conversion already,
// so a second one into StringArg is not allowed. The caller writes std::string_view{x}.
struct ConvertsToStringView {
    operator std::string_view() const { return "AAPL"; }
};

// Converts to std::string by value. Cannot be supported at all: that std::string would be made
// inside the StringArg constructor and die before take(). The caller writes std::string(x),
// which is then a std::string&& and moves.
struct ConvertsToStdString {
    operator std::string() const { return "AAPL"; }
};

// Other traits mean other semantics (say, comparing without case): not silently a string_view.
struct OtherTraits : std::char_traits<char> {};

} // namespace

TEST(StringArgTest, DerivedFromStdStringActsAsStdString) {
    TaggedString tagged(64, 'x');

    EXPECT_EQ(kind_of(tagged), Kind::string);
    EXPECT_EQ(kind_of(std::move(tagged)), Kind::rvalue_string);
}

TEST(StringArgTest, TakeFromDerivedRvalueMovesOnlyTheText) {
    // As with a plain std::string&& parameter: the std::string part is moved out,
    // the derived class's own members stay as they were.
    TaggedString tagged(64, 'x');
    const char* buffer = tagged.data();

    zecap::String kept = take(std::move(tagged));

    EXPECT_EQ(kept.view().data(), buffer);
    EXPECT_TRUE(tagged.empty()); // NOLINT(bugprone-use-after-move): checking the moved-from state
    EXPECT_EQ(tagged.tag, 42);
}

TEST(StringArgTest, StringLikeTypeIsAcceptedThroughAnExplicitView) {
    EXPECT_EQ(kind_of(std::string_view{ConvertsToStringView{}}), Kind::view);
    EXPECT_EQ(kind_of(std::string(ConvertsToStdString{})), Kind::rvalue_string);
}

TEST(StringArgTest, LambdaReturningStdStringIsMoved) {
    const char* returned_buffer = nullptr;
    auto make = [&returned_buffer] {
        std::string s(64, 'x');
        returned_buffer = s.data();
        return s;
    };

    zecap::String kept = take(make());

    EXPECT_EQ(kept.view().data(), returned_buffer);
}

TEST(StringArgTest, LambdaReturningConstStdStringIsCopied) {
    // A const value cannot be moved from: returning `const std::string` costs a copy.
    auto make_const = []() -> const std::string { return std::string(64, 'y'); };

    EXPECT_EQ(kind_of(make_const()), Kind::string);
    EXPECT_EQ(take(make_const()), std::string(64, 'y'));
}

// A lambda itself is not a string: StringArg calls nothing and has no catch-all template.
using MakeStringLambda = decltype([] { return std::string("AAPL"); });
static_assert(!std::is_convertible_v<MakeStringLambda, StringArg>);
static_assert(!std::is_constructible_v<StringArg, MakeStringLambda>);

// Only look like strings: rejected, nothing is turned into a string behind the caller's back.
static_assert(!std::is_convertible_v<ConvertsToStringView, StringArg>);
static_assert(!std::is_convertible_v<ConvertsToStdString, StringArg>);
static_assert(!std::is_convertible_v<std::vector<char>, StringArg>);
static_assert(!std::is_convertible_v<std::basic_string<char, OtherTraits>, StringArg>);
static_assert(!std::is_convertible_v<const char8_t (&)[4], StringArg>);
static_assert(!std::is_convertible_v<const wchar_t (&)[4], StringArg>);

// --- Compile-time contract ---------------------------------------------------------------

// Passed in two registers: 16 bytes, trivially movable and destructible.
static_assert(sizeof(StringArg) == 2 * sizeof(void*));
static_assert(std::is_trivially_move_constructible_v<StringArg>);
static_assert(std::is_trivially_destructible_v<StringArg>);

// Only a parameter: no copies, no assignment; passing it on takes std::move.
static_assert(!std::is_copy_constructible_v<StringArg>);
static_assert(!std::is_copy_assignable_v<StringArg>);
static_assert(!std::is_move_assignable_v<StringArg>);

// take() only on an rvalue: `std::move(arg).take()`, never `arg.take()`.
// (In concepts: outside a template, an invalid requires-expression is an error, not false.)
template <class T>
concept takes_from_lvalue = requires(T& arg) { arg.take(); };
template <class T>
concept takes_from_rvalue = requires(T& arg) { std::move(arg).take(); };
static_assert(!takes_from_lvalue<StringArg>);
static_assert(takes_from_rvalue<StringArg>);

// Accepts every kind of string, and nothing else.
static_assert(std::is_constructible_v<StringArg, const char (&)[5]>);
static_assert(std::is_constructible_v<StringArg, zecap::StringLiteral>);
static_assert(std::is_constructible_v<StringArg, char (&)[5]>);
static_assert(std::is_constructible_v<StringArg, const char*>);
static_assert(std::is_constructible_v<StringArg, char*>);
static_assert(std::is_constructible_v<StringArg, std::string_view>);
static_assert(std::is_constructible_v<StringArg, const std::string&>);
static_assert(std::is_constructible_v<StringArg, std::string&&>);
static_assert(std::is_constructible_v<StringArg, const std::string&&>);
static_assert(std::is_constructible_v<StringArg, const std::pmr::string&>);
static_assert(std::is_constructible_v<StringArg, const zecap::String&>);
static_assert(std::is_constructible_v<StringArg, zecap::String&&>);
static_assert(!std::is_constructible_v<StringArg, std::nullptr_t>);
static_assert(!std::is_constructible_v<StringArg, int>);
static_assert(!std::is_constructible_v<StringArg, char>);

// Every way in is implicit: callers write f("AAPL"), f(s), not f(StringArg{s}).
static_assert(std::is_convertible_v<const char*, StringArg>);
static_assert(std::is_convertible_v<std::string_view, StringArg>);
static_assert(std::is_convertible_v<const std::string&, StringArg>);
static_assert(std::is_convertible_v<std::string&&, StringArg>);
static_assert(std::is_convertible_v<const zecap::String&, StringArg>);

static_assert(std::is_nothrow_constructible_v<StringArg, std::string_view>);
static_assert(std::is_nothrow_constructible_v<StringArg, const std::string&>);
static_assert(std::is_nothrow_constructible_v<StringArg, std::string&&>);

// --- Several arguments that refer to the fields being written --------------------------------
// When the type of std::string parameters taken by value is replaced with StringArg, the copy
// moves from the call into the body. An argument that refers to a field of the same object then
// sees what the body has already written there: o.set(o.b, o.a), meant as a swap, is no longer
// one. These tests pin down which way of writing the body keeps the old behaviour.

namespace {

// Before the replacement: copies are made at the call, so the arguments never see the body.
struct StdPair {
    std::string a, b;
    void set(std::string x, std::string y) {
        a = std::move(x);
        b = std::move(y);
    }
};

struct Pair {
    zecap::String a, b;

    // take() every argument first, then move into the fields: the old by-value behaviour.
    void set_take(StringArg x, StringArg y) {
        zecap::String tx = std::move(x).take();
        zecap::String ty = std::move(y).take();
        a = std::move(tx);
        b = std::move(ty);
    }

    // assign() one field after another: reuses the fields' buffers, but y is read after a is
    // written. The same as with const std::string& parameters, which had this problem already.
    void set_assign(StringArg x, StringArg y) {
        a.assign(std::move(x));
        b.assign(std::move(y));
    }
};

const std::string long_a(64, 'a');
const std::string long_b(64, 'b');

} // namespace

TEST(StringArgAliasingTest, ByValueSwapsFieldsPassedBack) {
    StdPair p{long_a, long_b};
    p.set(p.b, p.a);
    EXPECT_EQ(p.a, long_b);
    EXPECT_EQ(p.b, long_a);
}

TEST(StringArgAliasingTest, TakeFirstSwapsLikeByValue) {
    for (const auto& [x, y] : {std::pair{std::string("AAPL"), std::string("MSFT")}, std::pair{long_a, long_b}}) {
        Pair p{zecap::String{x}, zecap::String{y}};
        p.set_take(p.b, p.a);
        EXPECT_EQ(p.a, y);
        EXPECT_EQ(p.b, x);

        p.set_take(std::move(p.b), std::move(p.a)); // moved out of the fields, then back in
        EXPECT_EQ(p.a, x);
        EXPECT_EQ(p.b, y);
    }
}

TEST(StringArgAliasingTest, AssignInOrderSeesTheFieldItHasWritten) {
    Pair p{zecap::String{long_a}, zecap::String{long_b}};
    p.set_assign(p.b, p.a);
    EXPECT_EQ(p.a, long_b);
    EXPECT_EQ(p.b, long_b); // not long_a: y referred to p.a, already overwritten
}

TEST(StringArgAliasingTest, FieldsHoldingLiteralsSwapEitherWay) {
    // A String that holds a literal is passed on as the literal itself, not as the field.
    Pair p{"AAPL", "MSFT"};
    p.set_assign(p.b, p.a);
    EXPECT_EQ(p.a, "MSFT");
    EXPECT_EQ(p.b, "AAPL");
    EXPECT_TRUE(p.a.is_literal());
    EXPECT_TRUE(p.b.is_literal());
}

TEST(StringArgAliasingTest, OneStringMovedAndCopiedIsTakenInBodyOrder) {
    // By value, f(std::move(s), s) leaves unspecified which parameter is made first. With
    // StringArg both refer to s until the body takes them, in the body's order: x first.
    std::string s = long_a;
    Pair p;
    p.set_take(std::move(s), s);
    EXPECT_EQ(p.a, long_a);
    EXPECT_TRUE(p.b.empty()); // s was moved from first; a moved-from long std::string is empty
}
