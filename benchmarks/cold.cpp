#include "cold.hpp"

#include <array>
#include <chrono>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <utility>

namespace bench::cold {
namespace {

// Other code: 8192 small functions, each its own instance of the template, with two branches
// that depend on the value passed through them, so that the predictor has nothing to reuse.
template <unsigned N>
[[gnu::noinline]] unsigned churn(unsigned x) noexcept {
    if (x & (1u << (N % 29))) {
        x = x * 2654435761u + N;
    } else {
        x ^= N * 40503u + 7;
    }
    if ((x >> (N % 13)) & 1u) {
        x += N * 3;
    } else {
        x -= N;
    }
    return x ^ (x >> 7);
}

constexpr unsigned block_size = 64;

template <unsigned Block, unsigned... I>
[[gnu::noinline]] unsigned churn_block(unsigned x, std::integer_sequence<unsigned, I...>) noexcept {
    ((x = churn<Block * block_size + I>(x)), ...);
    return x;
}

template <unsigned Block>
unsigned run_block(unsigned x) noexcept {
    return churn_block<Block>(x, std::make_integer_sequence<unsigned, block_size>{});
}

using BlockFn = unsigned (*)(unsigned) noexcept;

template <unsigned... B>
constexpr std::array<BlockFn, sizeof...(B)> make_blocks(std::integer_sequence<unsigned, B...>) {
    return {&run_block<B>...};
}

constexpr unsigned block_count = 128;
constexpr auto blocks = make_blocks(std::make_integer_sequence<unsigned, block_count>{});

// Other data, written one byte per cache line.
constexpr std::size_t data_size = std::size_t{1} << 20;
alignas(64) unsigned char data[data_size];

struct Amount {
    unsigned blocks;
    std::size_t bytes;
};

Amount amount(Level l) noexcept {
    switch (l) {
    case Level::l1:
        return {16, std::size_t{64} << 10};
    case Level::l2:
        return {block_count, data_size};
    case Level::off:
        break;
    }
    return {0, 0};
}

unsigned seed = 1;
volatile unsigned sink;

Level parse_level() noexcept {
    const char* value = std::getenv("ZECAP_BENCH_COLD");
    if (value == nullptr || *value == '\0') {
        return Level::off;
    }
    if (std::strcmp(value, "l1") == 0) {
        return Level::l1;
    }
    if (std::strcmp(value, "l2") == 0) {
        return Level::l2;
    }
    std::fprintf(stderr, "ZECAP_BENCH_COLD=%s: expected l1 or l2\n", value);
    std::abort();
}

} // namespace

Level level() noexcept {
    static const Level l = parse_level();
    return l;
}

void evict() noexcept {
    const Amount a = amount(level());
    unsigned x = ++seed * 0x9E3779B9u;
    for (unsigned b = 0; b < a.blocks; ++b) {
        x = blocks[b](x);
    }
    for (std::size_t i = 0; i < a.bytes; i += 64) {
        data[i] = static_cast<unsigned char>(data[i] + x);
    }
    benchmark::ClobberMemory();
    sink = x;
}

double ns_per_tick() noexcept {
    static const double value = [] {
        using clock = std::chrono::steady_clock;
        const auto c0 = clock::now();
        const std::uint64_t t0 = start();
        while (clock::now() - c0 < std::chrono::milliseconds(50)) {
        }
        const std::uint64_t t1 = stop();
        const auto c1 = clock::now();
        return std::chrono::duration<double, std::nano>(c1 - c0).count() / static_cast<double>(t1 - t0);
    }();
    return value;
}

std::uint64_t overhead_ticks() noexcept {
    static const std::uint64_t value = [] {
        std::uint64_t least = ~std::uint64_t{0};
        for (int i = 0; i < 10000; ++i) {
            const std::uint64_t t0 = start();
            const std::uint64_t t1 = stop();
            least = std::min(least, t1 - t0);
        }
        return least;
    }();
    return value;
}

} // namespace bench::cold
