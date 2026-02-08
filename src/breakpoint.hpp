// File: src/breakpoint.hpp
#pragma once
#include <cstdint>
#include <string>
#include <unordered_map>
#include <vector>

namespace dgpp {

class BreakpointManager {
public:
  struct BP {
    uint64_t addr = 0;
    bool enabled = false;
    bool temporary = false;
    uint8_t saved_byte = 0;
    std::string spec;
  };

  explicit BreakpointManager() = default;

  bool has(uint64_t addr) const;
  BP* get(uint64_t addr);
  const std::unordered_map<uint64_t, BP>& all() const;

  // Install/enable/disable
  void add(pid_t pid, uint64_t addr, const std::string& spec, bool temporary=false);
  void remove(pid_t pid, uint64_t addr);
  void enable(pid_t pid, uint64_t addr);
  void disable(pid_t pid, uint64_t addr);

  // Called when stopped with SIGTRAP to fix RIP and handle bp stepping semantics.
  // Returns true if a breakpoint was hit; hit_addr is set to bp address.
  bool handle_sigtrap(pid_t pid, uint64_t& hit_addr);

  // Utility for stepping over a breakpoint at current RIP if needed.
  void step_over_if_at_breakpoint(pid_t pid);

private:
  std::unordered_map<uint64_t, BP> bps_;
};

} // namespace dgpp
