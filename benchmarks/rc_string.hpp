#pragma once

#include <atomic>
#include <bit>
#include <compare>
#include <concepts>
#include <cstddef>
#include <cstdint>
#include <cstring>
#include <new>
#include <string>
#include <string_view>
#include <utility>

// Model B from the research, as a rough prototype for the benchmarks only, not part of the
// library: an immutable string with a reference count, as in const_string, lite_str, hipstr or
// QString. 16 bytes, three modes:
//   literal - refers to a string literal, no allocation, no counting;
//   inline  - up to 15 characters stored inside the object, no allocation (like hipstr);
//   shared  - a heap block with an atomic reference count: a copy is one atomic increment.
// Anything that is not a literal is copied once on the way in, a std::string&& too: unlike
// model A, this type cannot take over a std::string's buffer.
namespace bench {

class RcString {
public:
    RcString() noexcept
        : data_(""), bits_(0) {}

    template <std::size_t N>
    consteval RcString(const char (&s)[N]) noexcept
        : data_(s), bits_(N - 1) {}

    RcString(std::string_view s) { init(s); }
    RcString(const std::string& s) { init(s); }

    RcString(const RcString& other) noexcept
        : data_(other.data_), bits_(other.bits_) {
        if (mode() == Mode::shared) {
            header()->refs.fetch_add(1, std::memory_order_relaxed);
        }
    }

    RcString(RcString&& other) noexcept
        : data_(other.data_), bits_(other.bits_) {
        other.data_ = "";
        other.bits_ = 0;
    }

    RcString& operator=(RcString other) noexcept {
        std::swap(data_, other.data_);
        std::swap(bits_, other.bits_);
        return *this;
    }

    ~RcString() { release(); }

    std::string_view view() const noexcept {
        switch (mode()) {
        case Mode::inline_text:
            return {reinterpret_cast<const char*>(this), static_cast<std::size_t>(tag_byte() & inline_size_mask)};
        case Mode::shared:
            return {data_, static_cast<std::size_t>(bits_ & size_mask)};
        case Mode::literal:
            break;
        }
        return {data_, static_cast<std::size_t>(bits_)};
    }
    std::size_t size() const noexcept { return view().size(); }

    friend bool operator==(const RcString& a, std::string_view b) noexcept { return a.view() == b; }
    template <class S>
        requires std::same_as<S, RcString>
    friend bool operator==(const RcString& a, const S& b) noexcept {
        return a.view() == b.view();
    }

private:
    enum class Mode { literal, inline_text, shared };

    // On x86_64 the top byte of bits_ is the last byte of the object.
    static_assert(std::endian::native == std::endian::little);
    static constexpr std::uint64_t shared_bit = std::uint64_t{1} << 63;
    static constexpr std::uint64_t size_mask = shared_bit - 1;
    static constexpr unsigned char inline_bit = 0x40;
    static constexpr unsigned char inline_size_mask = 0x0f;
    static constexpr std::size_t inline_capacity = 15;

    struct alignas(8) Header {
        std::atomic<std::uint32_t> refs;
    };

    Mode mode() const noexcept {
        const unsigned char tag = tag_byte();
        if (tag & 0x80) {
            return Mode::shared;
        }
        return (tag & inline_bit) ? Mode::inline_text : Mode::literal;
    }
    unsigned char tag_byte() const noexcept { return static_cast<unsigned char>(bits_ >> 56); }
    Header* header() const noexcept {
        return reinterpret_cast<Header*>(const_cast<char*>(data_) - sizeof(Header));
    }

    void init(std::string_view s) {
        if (s.size() <= inline_capacity) {
            unsigned char bytes[16] = {};
            std::memcpy(bytes, s.data(), s.size());
            bytes[15] = static_cast<unsigned char>(inline_bit | s.size());
            std::memcpy(static_cast<void*>(this), bytes, sizeof(bytes));
            return;
        }
        void* raw = ::operator new(sizeof(Header) + s.size());
        auto* h = ::new (raw) Header{};
        h->refs.store(1, std::memory_order_relaxed);
        char* text = static_cast<char*>(raw) + sizeof(Header);
        std::memcpy(text, s.data(), s.size());
        data_ = text;
        bits_ = s.size() | shared_bit;
    }

    void release() noexcept {
        if (mode() == Mode::shared && header()->refs.fetch_sub(1, std::memory_order_acq_rel) == 1) {
            Header* h = header();
            h->~Header();
            ::operator delete(static_cast<void*>(h));
        }
    }

    const char* data_;
    std::uint64_t bits_;
};

static_assert(sizeof(RcString) == 16);

} // namespace bench
