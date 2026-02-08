// File: src/breakpoint.cpp
#include "breakpoint.hpp"
#include "ptrace.hpp"

#include <cstring>
#include <stdexcept>
#include <vector>

namespace dgpp {

static void write_byte_patch(pid_t pid, uint64_t addr, uint8_t new_byte, uint8_t* old_byte_out) {
  const uint64_t base = addr & ~uint64_t(7);
  const uint64_t off  = addr - base;

  uint64_t word = Ptrace::read_u64(pid, base);

  uint8_t bytes[8];
  std::memcpy(bytes, &word, 8);

  if (old_byte_out) *old_byte_out = bytes[off];
  bytes[off] = new_byte;

  std::vector<uint8_t> patch(bytes, bytes + 8);
  Ptrace::write_mem(pid, base, patch);
}

static uint8_t read_byte(pid_t pid, uint64_t addr) {
  const uint64_t base = addr & ~uint64_t(7);
  const uint64_t off  = addr - base;
  uint64_t word = Ptrace::read_u64(pid, base);
  uint8_t bytes[8];
  std::memcpy(bytes, &word, 8);
  return bytes[off];
}

Breakpoint* BreakpointManager::get(uint64_t addr) {
  auto it = bps_.find(addr);
  if (it == bps_.end()) return nullptr;
  return &it->second;
}

void BreakpointManager::install(pid_t pid, Breakpoint& bp) {
  if (!bp.enabled) return;
  if (bp.installed) return;

  uint8_t oldb = 0;
  write_byte_patch(pid, bp.addr, 0xCC, &oldb);

  bp.saved_byte = oldb;
  bp.has_saved = true;
  bp.installed = true;

  // hard sanity: verify the byte is actually 0xCC
  uint8_t now = read_byte(pid, bp.addr);
  if (now != 0xCC) {
    // try to restore if something went wrong
    if (bp.has_saved) {
      try { write_byte_patch(pid, bp.addr, bp.saved_byte, nullptr); } catch (...) {}
    }
    bp.installed = false;
    throw std::runtime_error("failed to install breakpoint (memory byte not 0xCC after patch)");
  }
}

void BreakpointManager::uninstall(pid_t pid, Breakpoint& bp) {
  if (!bp.installed) return;
  if (!bp.has_saved) {
    throw std::runtime_error("breakpoint uninstall: no saved byte");
  }

  write_byte_patch(pid, bp.addr, bp.saved_byte, nullptr);
  bp.installed = false;

  // sanity: verify restored
  uint8_t now = read_byte(pid, bp.addr);
  if (now == 0xCC) {
    throw std::runtime_error("failed to uninstall breakpoint (byte still 0xCC after restore)");
  }
}

void BreakpointManager::add(pid_t pid, uint64_t addr, const std::string& spec, bool temporary) {
  auto& bp = bps_[addr];
  bp.addr = addr;
  bp.spec = spec;
  bp.temporary = temporary;
  bp.enabled = true;

  install(pid, bp);
}

void BreakpointManager::remove(pid_t pid, uint64_t addr) {
  auto it = bps_.find(addr);
  if (it == bps_.end()) return;

  Breakpoint& bp = it->second;
  if (bp.installed) {
    uninstall(pid, bp);
  }
  bps_.erase(it);
}

bool BreakpointManager::handle_sigtrap(pid_t pid, uint64_t& bp_addr) {
  // On x86_64, after INT3 the kernel sets RIP to (addr + 1).
  auto regs = Ptrace::getregs(pid);
  const uint64_t rip = regs.rip;
  if (rip == 0) return false;

  const uint64_t hit_addr = rip - 1;
  auto it = bps_.find(hit_addr);
  if (it == bps_.end()) return false;

  Breakpoint& bp = it->second;
  if (!bp.enabled) return false;

  // We hit our breakpoint. Restore original byte and rewind RIP.
  if (bp.installed) {
    uninstall(pid, bp);
  }

  regs.rip = hit_addr;
  Ptrace::setregs(pid, regs);

  bp_addr = hit_addr;
  return true;
}

void BreakpointManager::step_over_if_at_breakpoint(pid_t pid) {
  auto regs = Ptrace::getregs(pid);
  const uint64_t rip = regs.rip;

  auto it = bps_.find(rip);
  if (it == bps_.end()) return;

  Breakpoint& bp = it->second;
  if (!bp.enabled) return;

  // If we're stopped exactly at the breakpoint address and INT3 is not installed,
  // we need to single-step the real instruction, then re-install INT3.
  if (bp.installed) {
    // If somehow installed while RIP is at addr, continuing would immediately trap again.
    // Temporarily remove it for the step.
    uninstall(pid, bp);
  }

  // single-step one instruction
  Ptrace::singlestep(pid);
  (void)Ptrace::wait(pid);

  // re-install if still enabled
  install(pid, bp);
}

} // namespace dgpp
