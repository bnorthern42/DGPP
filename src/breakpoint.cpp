// File: src/breakpoint.cpp
#include "breakpoint.hpp"
#include "ptrace.hpp"
#include <stdexcept>

namespace dgpp {

static uint8_t read_byte(pid_t pid, uint64_t addr) {
  uint64_t w = Ptrace::read_u64(pid, addr);
  return (uint8_t)(w & 0xFF);
}

static void write_byte(pid_t pid, uint64_t addr, uint8_t b) {
  uint64_t w = Ptrace::read_u64(pid, addr);
  uint64_t nw = (w & ~0xFFULL) | (uint64_t)b;
  Ptrace::write_u64(pid, addr, nw);
}

bool BreakpointManager::has(uint64_t addr) const {
  return bps_.find(addr) != bps_.end();
}

BreakpointManager::BP* BreakpointManager::get(uint64_t addr) {
  auto it = bps_.find(addr);
  if (it == bps_.end()) return nullptr;
  return &it->second;
}

const std::unordered_map<uint64_t, BreakpointManager::BP>& BreakpointManager::all() const {
  return bps_;
}

void BreakpointManager::add(pid_t pid, uint64_t addr, const std::string& spec, bool temporary) {
  if (has(addr)) {
    // If already exists, just mark temporary if requested.
    auto* bp = get(addr);
    if (temporary) bp->temporary = true;
    return;
  }
  BP bp;
  bp.addr = addr;
  bp.temporary = temporary;
  bp.spec = spec;

  bp.saved_byte = read_byte(pid, addr);
  write_byte(pid, addr, 0xCC);
  bp.enabled = true;

  bps_.emplace(addr, bp);
}

void BreakpointManager::remove(pid_t pid, uint64_t addr) {
  auto it = bps_.find(addr);
  if (it == bps_.end()) return;
  if (it->second.enabled) {
    write_byte(pid, addr, it->second.saved_byte);
    it->second.enabled = false;
  }
  bps_.erase(it);
}

void BreakpointManager::enable(pid_t pid, uint64_t addr) {
  auto* bp = get(addr);
  if (!bp) throw std::runtime_error("enable: no breakpoint at addr");
  if (bp->enabled) return;
  bp->saved_byte = read_byte(pid, addr);
  write_byte(pid, addr, 0xCC);
  bp->enabled = true;
}

void BreakpointManager::disable(pid_t pid, uint64_t addr) {
  auto* bp = get(addr);
  if (!bp) throw std::runtime_error("disable: no breakpoint at addr");
  if (!bp->enabled) return;
  write_byte(pid, addr, bp->saved_byte);
  bp->enabled = false;
}

bool BreakpointManager::handle_sigtrap(pid_t pid, uint64_t& hit_addr) {
  // SIGTRAP could be breakpoint or single-step.
  // Breakpoint hit: RIP points to addr+1, check addr = RIP-1
  auto regs = Ptrace::getregs(pid);
  uint64_t rip = regs.rip;
  uint64_t addr = rip - 1;
  auto* bp = get(addr);
  if (!bp || !bp->enabled) return false;

  // Adjust RIP back to breakpoint address
  regs.rip = addr;
  Ptrace::setregs(pid, regs);

  hit_addr = addr;

  // Classic "step over breakpoint" dance:
  disable(pid, addr);
  Ptrace::singlestep(pid);
  auto ev = Ptrace::wait(pid);
  if (!ev.stopped) throw std::runtime_error("expected stop after single-step over breakpoint");
  enable(pid, addr);

  return true;
}

void BreakpointManager::step_over_if_at_breakpoint(pid_t pid) {
  auto regs = Ptrace::getregs(pid);
  uint64_t rip = regs.rip;
  auto* bp = get(rip);
  if (bp && bp->enabled) {
    // This would be unusual (RIP exactly at bp) because INT3 triggers at RIP+1,
    // but keep for safety: temporarily disable then step.
    disable(pid, rip);
    Ptrace::singlestep(pid);
    auto ev = Ptrace::wait(pid);
    (void)ev;
    enable(pid, rip);
  }
}

} // namespace dgpp
