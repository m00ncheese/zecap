#include "field_read_sinks.hpp"

#include <string_view>

namespace bench {

namespace {
inline std::size_t touch(std::string_view s) { return s.size() + static_cast<unsigned char>(s[0]); }
} // namespace

std::size_t read_field(const StdHolder& h) { return touch(h.field); }
std::size_t read_field(const ZecapHolder& h) { return touch(h.field.view()); }

std::size_t scan_fields(std::span<const StdHolder> hs) {
    std::size_t sum = 0;
    for (const auto& h : hs) {
        sum += touch(h.field);
    }
    return sum;
}

std::size_t scan_fields(std::span<const ZecapHolder> hs) {
    std::size_t sum = 0;
    for (const auto& h : hs) {
        sum += touch(h.field.view());
    }
    return sum;
}

} // namespace bench
