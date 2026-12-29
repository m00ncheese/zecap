#pragma once

#include <algorithm>
#include <concepts>
#include <cstddef>
#include <cstdint>
#include <memory>
#include <string>
#include <string_view>
#include <utility>

#include <zecap/config.hpp>
#include <zecap/string.hpp>
#include <zecap/string_literal.hpp>

namespace zecap {

// A string parameter: one signature for any string, whether the function only reads it or
// keeps it. It remembers what the caller passed, so that keeping it costs no extra copy:
//
//   void User::set_name(zecap::StringArg name) { name_ = std::move(name).take(); }
//
//   set_name("guest");              // literal: 0 copies, name_ refers to the literal
//   set_name(std::move(name));      // temporary std::string: moved, 0 copies
//   set_name(name);                 // std::string or string_view: copied once, in take()
//
// A function that only reads calls view() and copies nothing. A field overwritten again and
// again keeps its buffer with `name_.assign(std::move(name))` instead of take().
//
// Only as a function parameter: it refers to the caller's string, which lives until the call
// returns. Copying is forbidden; to pass it on to another function, move it:
// `next_layer(std::move(name))`. Do not store it in a member; store the result of take().
// The same goes for a lambda run after the call returns, such as a callback put in a queue:
// it must not capture the StringArg, by reference or by move, but what take() returns:
//   queue.post([t = std::move(name).take()] { use(t.view()); });
// Neither the compiler nor ZECAP_LIFETIMEBOUND catches such a capture.
//
// 16 bytes, trivially movable and destructible, so it is passed in two registers.
class StringArg {
public:
    // What the caller passed; decides what take() does.
    enum class Kind : std::uint8_t {
        literal,       // a string literal: take() refers to it, no copy
        view,          // any other text that is only viewed: take() copies it
        string,        // a const std::string&: take() copies it
        rvalue_string, // a std::string&&: take() moves it
    };

    // String literals. consteval: a local `const char s[] = "..."` is a compile error.
    template <std::size_t N>
    consteval StringArg(const char (&s)[N]) noexcept
        : StringArg(StringLiteral{s}) {}

    constexpr StringArg(StringLiteral literal) noexcept
        : StringArg(Kind::literal, literal.view()) {}

    // Mutable character arrays: viewed up to the first '\0', or whole if there is none.
    template <std::size_t N>
    constexpr StringArg(char (&s ZECAP_LIFETIMEBOUND)[N]) noexcept
        : StringArg(Kind::view, std::string_view{s, static_cast<std::size_t>(std::find(s, s + N, '\0') - s)}) {}

    // Pointers. Templated so that it does not compete with the literal overload for arrays:
    // a non-template const char* constructor would win and swallow literals.
    template <class T>
        requires std::same_as<T, const char*> || std::same_as<T, char*>
    constexpr StringArg(T s ZECAP_LIFETIMEBOUND) noexcept
        : StringArg(Kind::view, s ? std::string_view{s} : std::string_view{}) {}

    // A null pointer constant has no text: say so at compile time.
    StringArg(std::nullptr_t) = delete;

    constexpr StringArg(std::string_view s ZECAP_LIFETIMEBOUND) noexcept
        : StringArg(Kind::view, s) {}

    constexpr StringArg(const std::string& s ZECAP_LIFETIMEBOUND) noexcept
        : ptr_(&s), bits_(pack(Kind::string, 0)) {}

    constexpr StringArg(std::string&& s ZECAP_LIFETIMEBOUND) noexcept
        : ptr_(&s), bits_(pack(Kind::rvalue_string, 0)) {}

    // Strings with another allocator, such as std::pmr::string: viewed. Their buffer cannot
    // move into a std::string, so take() copies them in any case.
    template <class Alloc>
        requires(!std::same_as<Alloc, std::allocator<char>>)
    constexpr StringArg(const std::basic_string<char, std::char_traits<char>, Alloc>& s ZECAP_LIFETIMEBOUND) noexcept
        : StringArg(Kind::view, std::string_view{s}) {}

    // A String passed on keeps what it is: a literal stays a literal, an owned string is
    // copied by take(), or moved if the String was an rvalue.
    constexpr StringArg(const String& s ZECAP_LIFETIMEBOUND) noexcept
        : ptr_(s.is_literal_ ? static_cast<const void*>(s.literal_.data()) : &s.owned_),
          bits_(s.is_literal_ ? pack(Kind::literal, s.literal_.size()) : pack(Kind::string, 0)) {}

    constexpr StringArg(String&& s ZECAP_LIFETIMEBOUND) noexcept
        : ptr_(s.is_literal_ ? static_cast<const void*>(s.literal_.data()) : &s.owned_),
          bits_(s.is_literal_ ? pack(Kind::literal, s.literal_.size()) : pack(Kind::rvalue_string, 0)) {}

    // Move only: to pass it on, `next(std::move(arg))`. Trivial, so it stays in registers.
    StringArg(const StringArg&) = delete;
    StringArg& operator=(const StringArg&) = delete;
    StringArg(StringArg&&) noexcept = default;
    StringArg& operator=(StringArg&&) = delete;
    ~StringArg() = default;

    constexpr Kind kind() const noexcept { return static_cast<Kind>(bits_ & kind_mask); }

    constexpr std::string_view view() const noexcept {
        if (is_string_kind()) {
            return *string_ptr();
        }
        return text();
    }
    constexpr std::size_t size() const noexcept { return view().size(); }
    constexpr bool empty() const noexcept { return size() == 0; }

    // The string to keep. Only on an rvalue, `std::move(arg).take()`, because it may move
    // the caller's string out: a literal is referred to, a std::string&& is moved,
    // anything else is copied.
    constexpr String take() && {
        // The literal case inline and the rest out of line: a compiler that inlines a short
        // take() keeps a literal's pointer and size in registers, while the whole switch, with
        // its std::string copies, was too big for Clang to inline at all.
        if (kind() == Kind::literal) {
            return String(String::LiteralTag{}, text());
        }
        return std::move(*this).take_owned();
    }

private:
    // String::assign reads the argument's std::string directly.
    friend class String;

    constexpr String take_owned() && {
        switch (kind()) {
        case Kind::literal:
            return String(String::LiteralTag{}, text());
        case Kind::rvalue_string:
            return String(std::move(*const_cast<std::string*>(string_ptr())));
        case Kind::string:
            return String(*string_ptr());
        case Kind::view:
            break;
        }
        return String(text());
    }

    // The kind in the low two bits and the size above them: the size is one shift, bits_ >> 2.
    // With the kind in the top bits the size was bits_ & 0x3FFF'FFFF'FFFF'FFFF, and Clang made
    // that `mov $62, %al; bzhi %rax, ...`: a write to AL merges with the old RAX, often the
    // caller's last result, so every read waited for the instructions before the call.
    static constexpr unsigned size_shift = 2;
    static constexpr std::size_t kind_mask = (std::size_t{1} << size_shift) - 1;

    static constexpr std::size_t pack(Kind kind, std::size_t size) noexcept {
        return (size << size_shift) | static_cast<std::size_t>(kind);
    }

    constexpr StringArg(Kind kind, std::string_view s) noexcept
        : ptr_(s.data()), bits_(pack(kind, s.size())) {}

    // string and rvalue_string are the kinds 2 and 3: bit 1 alone tells them apart.
    static_assert(static_cast<int>(Kind::string) == 2 && static_cast<int>(Kind::rvalue_string) == 3);
    constexpr bool is_string_kind() const noexcept { return (bits_ & 2) != 0; }

    // The characters of a literal or a view, read without looking at the kind again.
    constexpr std::string_view text() const noexcept {
        return {static_cast<const char*>(ptr_), bits_ >> size_shift};
    }
    constexpr const std::string* string_ptr() const noexcept {
        return static_cast<const std::string*>(ptr_);
    }

    // literal, view: the characters, and the size in the low bits of bits_.
    // string, rvalue_string: the std::string, which knows its own size.
    const void* ptr_;
    // The kind in the low two bits, the size (for literal and view) above them.
    std::size_t bits_;
};

// The kind is looked at here, inline, once; a literal is kept here too, and every other kind
// goes on to a small function of its own, out of line. With all four kinds in one function the
// compilers kept the literal, the cheapest of them, behind three comparisons and the saving of
// six registers that only the std::string branches need; Clang did not inline assign() at all,
// so a loop of assign()s, such as one keeping a list of strings, paid a call per element even
// for literals. One out-of-line function for the three other kinds still saved six registers
// on every path, and made a const std::string& 30% slower in GCC; one function per kind saves
// only what that kind needs.
inline String& String::assign(StringArg arg) {
    const StringArg::Kind kind = arg.kind();
    if (kind == StringArg::Kind::literal) {
        // Refer to the literal, straight from the argument: see operator=(String&&).
        const std::string_view text = arg.text();
        destroy();
        std::construct_at(&literal_, text.data(), text.size());
        is_literal_ = true;
        return *this;
    }
    if (kind == StringArg::Kind::view) {
        return assign_view(arg.text());
    }
    if (kind == StringArg::Kind::string) {
        return assign_copy(*arg.string_ptr());
    }
    return assign_move(*const_cast<std::string*>(arg.string_ptr()));
}

// The three below go straight to the std::string operation that fits: no String in between,
// and no second look at the kind through view(). A String that holds a literal (an empty one
// too) has no buffer to reuse, so an owned string is built in place.

ZECAP_NOINLINE inline String& String::assign_view(std::string_view text) {
    if (is_literal_) {
        become_owned(text);
    } else {
        // assign(data, size) handles text inside our own buffer, as in field.assign(field.view()).
        owned_.assign(text.data(), text.size());
    }
    return *this;
}

ZECAP_NOINLINE inline String& String::assign_copy(const std::string& source) {
    if (is_literal_) {
        become_owned(source);
    } else {
        // Copy assignment rather than assign(data, size): it skips the check for text that
        // overlaps our own buffer, and handles field.assign(field) on its own.
        owned_ = source;
    }
    return *this;
}

// Nothing to copy: take the caller's buffer, moved straight into the field.
ZECAP_NOINLINE inline String& String::assign_move(std::string& source) {
    if (is_literal_) {
        become_owned(std::move(source));
    } else if (&source != &owned_) { // field.assign(std::move(field)) keeps the text
        owned_ = std::move(source);
    }
    return *this;
}

} // namespace zecap
