// File: src/debugger.hpp
#pragma once
#include "breakpoint.hpp"
#include "commands.hpp"
#include "dwarf.hpp"
#include "elf.hpp"
#include "json.hpp"
#include "ptrace.hpp"
#include "result.hpp"
#include <optional>
#include <cstdint>
#include <string>
#include <vector>

namespace dgpp {

enum class SessionState { Idle, Running, Stopped, Exited };

struct TargetInfo {
  pid_t pid = -1;
  std::string exe_path;
  uint64_t exe_base = 0;
  bool is_pie = false;
};

class Debugger {
public:
  Debugger();

  bool json_mode() const;
  void set_json_mode(bool on);

  CommandResult execute(const Command& c);

  // Helpers for main to run command scripts.
  CommandResult run_script_file(const std::string& path);

private:
  // session
  SessionState state_ = SessionState::Idle;
  TargetInfo target_;

  // resolvers
  std::optional<ElfFile> elf_;
  std::optional<DwarfResolver> dwarf_;

  BreakpointManager bpm_;

  // internal ops
  CommandResult cmd_help();
  CommandResult cmd_launch(const std::vector<std::string>& argv);
  CommandResult cmd_attach(pid_t pid);
  CommandResult cmd_detach();
  CommandResult cmd_continue();
  CommandResult cmd_interrupt();
  CommandResult cmd_step();
  CommandResult cmd_next();
  CommandResult cmd_finish();

  CommandResult cmd_break(const std::string& spec);
  CommandResult cmd_clear(const std::string& spec);
  CommandResult cmd_info_break();

  CommandResult cmd_regs();
  CommandResult cmd_setreg(const std::string& name, const std::string& expr);

  CommandResult cmd_examine(const ExamineSpec& xs);
  CommandResult cmd_memwrite(const std::string& addr_expr, const std::vector<uint8_t>& bytes);

  CommandResult cmd_eval(const std::string& expr);

  CommandResult make_error(const std::string& cmd, const std::string& err) const;
  CommandResult make_ok(const std::string& cmd, const JsonValue& result) const;

  // resolution
  bool ensure_loaded_resolvers(std::string& err);
  bool refresh_target_maps(std::string& err);

  bool resolve_break_spec_to_addr(const std::string& spec, uint64_t& out_addr, std::string& out_norm, std::string& err);

  // stop handling
  CommandResult wait_and_report_stop(const std::string& cmdname);

  // backtrace
  CommandResult cmd_bt();
  SourceLocation resolve_location(uint64_t rip);

  // memory read helper for expr deref
  static uint64_t memread_cb(void* user, uint64_t addr);
  uint64_t memread_u64(uint64_t addr);

  bool json_mode_ = false;
};

} // namespace dgpp
