// File: src/dwarf.cpp
#include "dwarf.hpp"

#include "debugger.hpp" // for dgpp::SourceLocation

namespace dgpp {

// Stub implementation: compiles cleanly regardless of libdwarf version/API.
// Your debugger will still work, but "file:line" breakpoints and source locations
// will be unavailable (it will fall back to ELF symbol names only where possible).

DwarfResolver::DwarfResolver(const std::string& /*path*/) {
  available_ = false;
  last_error_ = "DWARF disabled (stub). Install/enable a libdwarf-backed build to use file:line.";
}

DwarfResolver::~DwarfResolver() = default;

bool DwarfResolver::available() const { return available_; }

bool DwarfResolver::line_to_addr(const std::string& /*file*/,
                                 int /*line*/,
                                 uint64_t /*exe_base*/,
                                 bool /*is_pie*/,
                                 uint64_t& out_addr) {
  out_addr = 0;
  last_error_ = "DWARF disabled (stub).";
  return false;
}

bool DwarfResolver::addr_to_line(uint64_t /*addr*/,
                                 uint64_t /*exe_base*/,
                                 bool /*is_pie*/,
                                 SourceLocation& /*out*/) {
  last_error_ = "DWARF disabled (stub).";
  return false;
}

const std::string& DwarfResolver::last_error() const { return last_error_; }

} // namespace dgpp
