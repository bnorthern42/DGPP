// File: src/breakpoint.hpp
#pragma once
#include <cstdint>
#include <map>
#include <string>

namespace dgpp {

struct Breakpoint {
  uint64_t addr = 0;
  std::string spec;
  bool enabled = false;     // logical "enabled" (user intent)
  bool temporary = false;

  // internal state
  bool installed = false;   // whether INT3 is currently present in memory
  uint8_t saved_byte = 0;   // original byte at addr (only valid if ever installed)
  bool has_saved = false;
};

class BreakpointManager {
public:
  void add(pid_t pid, uint64_t addr, const std::string& spec, bool temporary);
  void remove(pid_t pid, uint64_t addr);

  Breakpoint* get(uint64_t addr);
  const std::map<uint64_t, Breakpoint>& all() const { return bps_; }

  // Called when we receive SIGTRAP. If stop is due to our breakpoint,
  // returns true and fills bp_addr with the breakpoint address.
  bool handle_sigtrap(pid_t pid, uint64_t& bp_addr);

  // If currently stopped *at* a breakpoint address, single-step the real instruction
  // and re-install INT3 so "continue" works naturally.
  void step_over_if_at_breakpoint(pid_t pid);

private:
  std::map<uint64_t, Breakpoint> bps_;

  void install(pid_t pid, Breakpoint& bp);
  void uninstall(pid_t pid, Breakpoint& bp);

  static uint64_t align8(uint64_t x) { return x & ~uint64_t(7); }
};

} // namespace dgpp
