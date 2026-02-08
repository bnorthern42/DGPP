// File: src/commands.hpp
#pragma once
#include <cstdint>
#include <string>
#include <vector>

namespace dgpp {

enum class CmdKind {
  Help, Quit,
  Launch, Attach, Detach,
  Continue, Interrupt,
  Step, Next, Finish,
  Break, Clear, InfoBreak,
  Regs, SetReg,
  Examine, MemWrite,
  Eval,
  JsonOn, JsonOff,
  Script,
  Unknown
};

struct ExamineSpec {
  uint64_t count = 16;
  enum class Unit { Byte, Word4, Word8 } unit = Unit::Byte;
  std::string expr; // address expression
};

struct Command {
  CmdKind kind = CmdKind::Unknown;
  std::string raw;
  std::vector<std::string> args;

  // Specific fields
  std::vector<std::string> launch_argv;
  pid_t attach_pid = -1;

  std::string bp_spec;     // "main" or "file:line" or "0x..."
  std::string clear_spec;

  std::string setreg_name;
  std::string setreg_expr;

  ExamineSpec xspec;

  std::string memwrite_addr_expr;
  std::vector<uint8_t> memwrite_bytes;

  std::string eval_expr;

  std::string script_path;
};

Command parse_command_line(const std::string& line);

} // namespace dgpp
