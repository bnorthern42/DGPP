// File: src/dwarf.hpp
#pragma once

#include <cstdint>
#include <string>

namespace dgpp {

// NOTE: This must be a *full* definition (not a forward-decl), because debugger.cpp
// creates SourceLocation objects by value.
struct SourceLocation {
  uint64_t addr = 0;
  std::string function;
  std::string file;
  int line = 0;
};

// Minimal interface. Implementation can be real (libdwarf) or stubbed.
class DwarfResolver {
public:
  explicit DwarfResolver(const std::string& path);
  ~DwarfResolver();

  bool available() const;

  bool line_to_addr(const std::string& file,
                    int line,
                    uint64_t exe_base,
                    bool is_pie,
                    uint64_t& out_addr);

  bool addr_to_line(uint64_t addr,
                    uint64_t exe_base,
                    bool is_pie,
                    SourceLocation& out);

  const std::string& last_error() const;

private:
  bool available_ = false;
  std::string last_error_;
};

} // namespace dgpp
