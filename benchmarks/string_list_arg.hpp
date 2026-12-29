#pragma once

#include <concepts>
#include <cstddef>
#include <cstdint>
#include <initializer_list>
#include <iterator>
#include <ranges>
#include <span>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

#include <zecap/config.hpp>
#include <zecap/string_arg.hpp>

// A prototype for the benchmarks, not part of the library: StringArg one level up, a parameter
// for a list of strings. One signature, whether the function only reads the list or keeps it,
// and for any list the caller has:
//
//   void Item::set_tags(StringListArg tags) { tags_ = std::move(tags).take(); }
//   void Item::log_tags(StringListArg tags) { tags.for_each([](std::string_view t) { log(t); }); }
//
//   set_tags({"AAPL", "MSFT"});      // literals: no string is copied
//   set_tags(names);                 // const std::vector<std::string>&: read in place, take() copies
//   set_tags(std::move(names));      // std::vector<std::string>&&: take() moves
//   set_tags(views);                 // string_views (vector, array, span): take() copies
//   set_tags({"AAPL", name, std::move(tmp)}); // mixed: each element keeps its own kind
//
// A braced list is a std::initializer_list<StringArg>. Its elements are const, but a const
// StringArg still refers to the caller's string, which is not: take() moves a std::string&&
// out of a braced list, which std::initializer_list<std::string> cannot do.
//
// Like StringArg: only a function parameter, refers to the caller's list, 16 bytes, move only.
namespace bench {

// A contiguous sized range of exactly T, e.g. std::vector<T>, std::array<T, N>, std::span<const T>.
template <class R, class T>
concept contiguous_range_of = std::ranges::contiguous_range<R> && std::ranges::sized_range<R> &&
                              std::same_as<std::ranges::range_value_t<R>, T>;

class StringListArg {
public:
    enum class Kind : std::uint8_t {
        args,          // a braced list of StringArg: each element decides on its own
        views,         // std::string_view elements: take() copies them
        strings,       // const std::string elements: take() copies them
        rvalue_vector, // a std::vector<std::string>&&: take() moves each string,
                       // take_strings() the whole vector
    };

    constexpr StringListArg(std::initializer_list<zecap::StringArg> list ZECAP_LIFETIMEBOUND) noexcept
        : StringListArg(Kind::args, list.begin(), list.size()) {}

    template <class R>
        requires contiguous_range_of<R, std::string_view>
    constexpr StringListArg(R&& views ZECAP_LIFETIMEBOUND) noexcept
        : StringListArg(Kind::views, std::ranges::data(views), std::ranges::size(views)) {}

    // An rvalue std::vector<std::string> goes to the overload below; any other range of
    // std::string, an rvalue std::array too, is copied by take().
    template <class R>
        requires contiguous_range_of<R, std::string>
    constexpr StringListArg(R&& strings ZECAP_LIFETIMEBOUND) noexcept
        : StringListArg(Kind::strings, std::ranges::data(strings), std::ranges::size(strings)) {}

    constexpr StringListArg(std::vector<std::string>&& strings ZECAP_LIFETIMEBOUND) noexcept
        : StringListArg(Kind::rvalue_vector, &strings, strings.size()) {}

    StringListArg(const StringListArg&) = delete;
    StringListArg& operator=(const StringListArg&) = delete;
    StringListArg(StringListArg&&) noexcept = default;
    StringListArg& operator=(StringListArg&&) = delete;
    ~StringListArg() = default;

    constexpr Kind kind() const noexcept { return static_cast<Kind>(bits_ & kind_mask); }
    constexpr std::size_t size() const noexcept { return bits_ >> size_shift; }
    constexpr bool empty() const noexcept { return size() == 0; }

    // One element. Looks at the kind of the list on every call, and for a braced list at the
    // kind of the element too: to go through the whole list, use for_each().
    constexpr std::string_view operator[](std::size_t i) const noexcept {
        switch (kind()) {
        case Kind::args:
            return args()[i].view();
        case Kind::views:
            return views()[i];
        case Kind::strings:
            return strings()[i];
        case Kind::rvalue_vector:
            break;
        }
        return (*vector())[i];
    }

    // No begin() and end(), on purpose: a range-for would look at the kind on every element.
    // GCC moves that check out of the loop, Clang does not: it turns it into a jump table, an
    // indirect jump per element, and the loop cost 23-27 ns instead of 14-18.5 with for_each.
    // A chain of ifs did not help: Clang turned it into the
    // same jump table. A kind known only at run time cannot be moved out of a loop the iterator
    // does not own, so the list is walked by for_each(), which owns the loop.

    // The way to go through the list: calls f(std::string_view) for every element, looking at
    // the kind of the list once, not once per element. A template, but on the callee's side: the function that takes the
    // list stays an ordinary one, in a .cpp file.
    template <class F>
    constexpr void for_each(F&& f) const {
        const std::size_t n = size();
        switch (kind()) {
        case Kind::args:
            for (std::size_t i = 0; i < n; ++i) {
                f(args()[i].view());
            }
            return;
        case Kind::views:
            for (std::size_t i = 0; i < n; ++i) {
                f(views()[i]);
            }
            return;
        case Kind::strings:
            for (std::size_t i = 0; i < n; ++i) {
                f(std::string_view{strings()[i]});
            }
            return;
        case Kind::rvalue_vector:
            for (const std::string& s : *vector()) {
                f(std::string_view{s});
            }
            return;
        }
    }

    // The list to keep, as zecap::String: a literal is referred to, a std::string&& moved,
    // anything else copied. One malloc for the vector's array in any case, even for a
    // std::vector<std::string>&&, whose array holds std::string and not zecap::String.
    std::vector<zecap::String> take() && {
        switch (kind()) {
        case Kind::args:
            break;
        // Built by one constructor call, as a template's vector(first, last) would: the array
        // is allocated once and the strings are made in it one after another, with no check
        // for room. In take_strings(), reserve() and emplace_back() on every element were up
        // to 40% slower than the template in GCC and up to 75% in Clang; Clang did not inline
        // emplace_back() there and kept the vector in memory.
        case Kind::views:
            return std::vector<zecap::String>(views(), views() + size());
        case Kind::strings:
            return std::vector<zecap::String>(strings(), strings() + size());
        case Kind::rvalue_vector:
            return std::vector<zecap::String>(std::make_move_iterator(mutable_vector()->begin()),
                                              std::make_move_iterator(mutable_vector()->end()));
        }
        std::vector<zecap::String> out;
        out.reserve(size());
        for (const zecap::StringArg& arg : std::span{args(), size()}) {
            // Built in place: push_back(take()) put the new String in a temporary on the
            // stack, written as two 8-byte halves, which Clang then copied into the array
            // with one 16-byte load: a store-forwarding stall on every element, +84% on
            // short literals. assign() writes the fields one by one, straight from the
            // argument (see String::operator=(String&&)).
            // assign() does not change the StringArg itself, only the string it refers to,
            // so passing on a const element of the braced list is safe.
            out.emplace_back().assign(std::move(const_cast<zecap::StringArg&>(arg)));
        }
        return out;
    }

    // The list to keep, as std::string: a std::vector<std::string>&& is moved whole, with no
    // malloc at all; anything else is copied, literals too.
    // Prototype limit: a std::string&& inside a braced list is copied here, not moved, because
    // StringArg does not give its std::string to anyone but String.
    std::vector<std::string> take_strings() && {
        switch (kind()) {
        case Kind::args:
            break;
        // One constructor call, for the reason given in take().
        case Kind::views:
            return std::vector<std::string>(views(), views() + size());
        case Kind::strings:
            return std::vector<std::string>(strings(), strings() + size());
        case Kind::rvalue_vector:
            return std::move(*mutable_vector());
        }
        // A braced list, element by element, as each has its own kind. Clang does not inline
        // emplace_back() here, and its code is slower with short literals than any ordinary
        // signature. take() keeps literals without a copy.
        // Through for_each(), not a loop of its own. With the loop, GCC first inlined into
        // take_strings() what it calls (emplace_back(), reserve(), the range constructors),
        // which made it 244 against an inline limit of 200 (max-inline-insns-single at -O3),
        // so take_strings() stayed a call and 8 short literals took 18% longer. With for_each() the loop is a function of its own when GCC
        // decides, take_strings() is 66, and it is inlined. A limit at one call site, not a rule.
        std::vector<std::string> out;
        out.reserve(size());
        for_each([&out](std::string_view s) { out.emplace_back(s); });
        return out;
    }

private:
    // The kind in the two low bits, as in StringArg: kind() is an `and`, size() a shift.
    // In the top bits, Clang computed the size as bits_ & 0x3FFF'FFFF'FFFF'FFFF with
    // `mov $62, %al; bzhi`, and that write to AL merges with the old RAX, the result of the
    // previous call: a false dependency.
    static constexpr std::size_t kind_mask = 3;
    static constexpr unsigned size_shift = 2;

    constexpr StringListArg(Kind kind, const void* ptr, std::size_t size) noexcept
        : ptr_(ptr), bits_((size << size_shift) | static_cast<std::size_t>(kind)) {}

    constexpr const zecap::StringArg* args() const noexcept { return static_cast<const zecap::StringArg*>(ptr_); }
    constexpr const std::string_view* views() const noexcept { return static_cast<const std::string_view*>(ptr_); }
    constexpr const std::string* strings() const noexcept { return static_cast<const std::string*>(ptr_); }
    constexpr const std::vector<std::string>* vector() const noexcept {
        return static_cast<const std::vector<std::string>*>(ptr_);
    }
    // Only for Kind::rvalue_vector, made from a non-const std::vector&&.
    constexpr std::vector<std::string>* mutable_vector() const noexcept {
        return const_cast<std::vector<std::string>*>(vector());
    }

    // args, views, strings: the first element; rvalue_vector: the std::vector itself.
    const void* ptr_;
    // The kind in the two low bits, the number of elements in the rest.
    std::size_t bits_;
};

} // namespace bench
