#pragma once

#include <compare>
#include <concepts>
#include <cstddef>
#include <memory>
#include <string>
#include <string_view>
#include <type_traits>
#include <utility>

#include <zecap/config.hpp>
#include <zecap/string_literal.hpp>

namespace zecap {

class StringArg;

// A string to keep: either a view of a string literal, or an owned std::string.
// A literal costs nothing to store or to copy; anything else is held in a std::string,
// so a temporary std::string moves in without a copy. No reference counting, no atomics.
//
// Usually made by StringArg::take(): a literal stays a literal, a temporary std::string is
// moved, anything else is copied once.
class String {
public:
    // Empty, as a literal: no allocation.
    constexpr String() noexcept
        : literal_{}, is_literal_(true) {}

    // String literals, directly: `zecap::String s = "guest";`. consteval, as in StringLiteral.
    template <std::size_t N>
    consteval String(const char (&s)[N]) noexcept
        : String(StringLiteral{s}) {}

    constexpr String(StringLiteral literal) noexcept
        : literal_(literal.view()), is_literal_(true) {}

    // Takes ownership: pass std::move(s) or a temporary to avoid a copy; an lvalue is copied.
    // Only std::string itself: a by-value std::string parameter would also take a const char*,
    // and `String s(ptr)` would then be ambiguous with the string_view constructor.
    template <class S>
        requires std::same_as<std::remove_cvref_t<S>, std::string>
    constexpr explicit String(S&& s) noexcept(std::is_rvalue_reference_v<S&&>)
        : owned_(std::forward<S>(s)), is_literal_(false) {}

    // Copies the text.
    constexpr explicit String(std::string_view s)
        : owned_(s), is_literal_(false) {}

    constexpr String(const String& other)
        : is_literal_(other.is_literal_) {
        if (is_literal_) {
            std::construct_at(&literal_, other.literal_.data(), other.literal_.size());
        } else {
            std::construct_at(&owned_, other.owned_);
        }
    }

    constexpr String(String&& other) noexcept
        : is_literal_(other.is_literal_) {
        if (is_literal_) {
            std::construct_at(&literal_, other.literal_.data(), other.literal_.size());
        } else {
            std::construct_at(&owned_, std::move(other.owned_));
        }
    }

    constexpr String& operator=(const String& other) {
        if (this == &other) {
            return *this;
        }
        if (!is_literal_ && !other.is_literal_) {
            owned_ = other.owned_; // reuses this string's buffer when it is big enough
        } else {
            *this = String(other);
        }
        return *this;
    }

    constexpr String& operator=(String&& other) noexcept {
        if (this == &other) {
            return *this;
        }
        if (other.is_literal_) {
            // A literal first, its pointer and size read into registers before anything else.
            // `field = std::move(arg).take()` leaves the new String in a stack temporary that
            // was just written as two 8-byte halves; copying the view as a whole, which the
            // compilers do for a plain view copy, reloads it as one 16-byte load, which the CPU
            // cannot forward from those two stores. On an Intel laptop that made the assignment
            // of a literal 3.3 times slower with GCC (5.0 ns instead of 1.5) and 2.5 times with
            // Clang (7.8 instead of 3.1). Constructors copy the view
            // field by field for the same reason.
            const std::string_view text = other.literal_;
            destroy();
            std::construct_at(&literal_, text.data(), text.size());
            is_literal_ = true;
            return *this;
        }
        if (!is_literal_) {
            owned_ = std::move(other.owned_);
            return *this;
        }
        std::construct_at(&owned_, std::move(other.owned_));
        is_literal_ = false;
        return *this;
    }

    constexpr ~String() { destroy(); }

    // Keeps a new value, like `*this = std::move(arg).take()`, but reuses this string's buffer:
    // a view or a const std::string& is copied into the buffer the field already has, with no
    // malloc when it is big enough. Pays off for a field overwritten again and again with
    // strings too long for the small string buffer (over 15 characters with libstdc++).
    // A literal is referred to and a std::string&& is moved, as with take().
    // Defined in <zecap/string_arg.hpp>, which a caller needs anyway to make a StringArg.
    String& assign(StringArg arg);

    constexpr std::string_view view() const noexcept {
        return is_literal_ ? literal_ : std::string_view{owned_};
    }
    constexpr std::size_t size() const noexcept { return view().size(); }
    constexpr bool empty() const noexcept { return view().empty(); }

    // True if the text is a string literal that is referred to, not owned.
    constexpr bool is_literal() const noexcept { return is_literal_; }

    constexpr operator std::string_view() const noexcept { return view(); }

    // Against string_view: covers std::string, StringLiteral and literals on either side
    // (C++20 rewrites the reversed and the != forms).
    friend constexpr bool operator==(const String& a, std::string_view b) noexcept {
        return a.view() == b;
    }
    friend constexpr std::strong_ordering operator<=>(const String& a, std::string_view b) noexcept {
        return a.view() <=> b;
    }

    // String against String needs its own overload: with only the one above, `a == b` matches it
    // both as written and reversed, each with a conversion on one side, which C++20 calls
    // ambiguous (compilers accept it with a warning, but std::equal_to<> fails).
    // A template limited to exactly String: a plain (const String&, const String&) overload
    // would make `s == "guest"` ambiguous instead, as a literal converts to String and to
    // string_view alike.
    template <class S>
        requires std::same_as<S, String>
    friend constexpr bool operator==(const String& a, const S& b) noexcept {
        return a.view() == b.view();
    }
    template <class S>
        requires std::same_as<S, String>
    friend constexpr std::strong_ordering operator<=>(const String& a, const S& b) noexcept {
        return a.view() <=> b.view();
    }

private:
    // StringArg::take() builds a literal String from a view it knows to be a literal,
    // and StringArg refers to an owned String's std::string to copy or move it.
    friend class StringArg;

    struct LiteralTag {};
    constexpr String(LiteralTag, std::string_view literal) noexcept
        : literal_(literal), is_literal_(true) {}

    // assign() for every kind but a literal, one function each, out of line: see assign().
    String& assign_view(std::string_view text);
    String& assign_copy(const std::string& source);
    String& assign_move(std::string& source);

    constexpr void destroy() noexcept {
        if (!is_literal_) {
            std::destroy_at(&owned_);
        }
    }

    // From a literal to an owned string built in place from args, with no String in between.
    // If building the std::string throws (bad_alloc), the literal stays, as it would have with
    // `*this = String(...)`.
    // Inline, into assign_view(), assign_copy() and assign_move(): out of line it was one more
    // function on the path from a literal (an empty field too) to an owned string, and in cold
    // code every function on the path costs its own cache lines and branch-predictor misses.
    template <class... Args>
    constexpr void become_owned(Args&&... args) {
        const std::string_view literal = literal_;
        try {
            std::construct_at(&owned_, std::forward<Args>(args)...);
        } catch (...) {
            std::construct_at(&literal_, literal.data(), literal.size());
            throw;
        }
        is_literal_ = false;
    }

    union {
        std::string_view literal_;
        std::string owned_;
    };
    bool is_literal_;
};

} // namespace zecap
