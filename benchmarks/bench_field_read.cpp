// Reading a string that is already kept (benchmark 12). Everything else measures getting a
// string into a field; this measures what a zecap::String field costs afterwards, on every read:
// view() checks the literal flag, and the field is 40 bytes instead of 32.
//
// Names:
//   field/get/<length>/<kind>   one getter call across a .cpp boundary
//   field/scan/<length>/<kind>  one call that reads 1024 fields in a loop
// <kind>: std (std::string field), literal and owned (zecap::String holding that kind),
// mixed (zecap::String, literal or owned at random: the flag branch cannot be predicted).
#include <memory>
#include <random>
#include <span>
#include <vector>

#include "bench_common.hpp"
#include "field_read_sinks.hpp"

namespace bench {
namespace {

constexpr std::size_t scan_size = 1024;

template <Length L>
zecap::String make_zecap(bool literal) {
    if (literal) {
        return L == Length::short_text ? zecap::String(BENCH_SHORT_LITERAL) : zecap::String(BENCH_LONG_LITERAL);
    }
    return zecap::String(text_string<L>());
}

enum class Kind { literal, owned, mixed };

template <Length L>
std::vector<ZecapHolder> make_zecap_fields(Kind kind, std::size_t n) {
    std::mt19937 random(12345);
    std::vector<ZecapHolder> fields(n);
    for (auto& f : fields) {
        const bool literal = kind == Kind::literal || (kind == Kind::mixed && (random() & 1));
        f.field = make_zecap<L>(literal);
    }
    return fields;
}

template <Length L>
std::vector<StdHolder> make_std_fields(std::size_t n) {
    std::vector<StdHolder> fields(n);
    for (auto& f : fields) {
        f.field = text_string<L>();
    }
    return fields;
}

template <class Holder>
void register_field(const std::string& name, std::vector<Holder> fields) {
    auto shared = std::make_shared<std::vector<Holder>>(std::move(fields));
    register_benchmark("field/get/" + name, [shared](benchmark::State& state) {
        const Holder* h = &(*shared)[0];
        run_read(state, [&] {
            benchmark::DoNotOptimize(h);
            return read_field(*h);
        });
    });
    register_benchmark("field/scan/" + name, [shared](benchmark::State& state) {
        const std::span<const Holder> all(*shared);
        run_read(state, [&] { return scan_fields(all); });
    });
}

template <Length L>
void register_length(const std::string& len) {
    register_field(len + "/std", make_std_fields<L>(scan_size));
    register_field(len + "/literal", make_zecap_fields<L>(Kind::literal, scan_size));
    register_field(len + "/owned", make_zecap_fields<L>(Kind::owned, scan_size));
    register_field(len + "/mixed", make_zecap_fields<L>(Kind::mixed, scan_size));
}

[[maybe_unused]] const bool registered = [] {
    register_length<Length::short_text>("short");
    register_length<Length::long_text>("long");
    return true;
}();

} // namespace
} // namespace bench
