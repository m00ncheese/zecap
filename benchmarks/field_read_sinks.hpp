#pragma once

// Reading a string already kept in a field (benchmark 12): the getter and a scan over many
// fields. A zecap::String field checks its literal flag on every view(); a std::string field
// does not. Defined in field_read_sinks.cpp, a separate translation unit, as the other sinks.
#include <cstddef>
#include <span>

#include "sinks.hpp"

namespace bench {

// A getter in a .cpp file: returns size plus the first character, so both pointer and size are read.
std::size_t read_field(const StdHolder& h);
std::size_t read_field(const ZecapHolder& h);

// The same over every field of an array: a loop of view() in one function.
std::size_t scan_fields(std::span<const StdHolder> hs);
std::size_t scan_fields(std::span<const ZecapHolder> hs);

} // namespace bench
