// File: src/commands.cpp
#include "commands.hpp"
#include "util.hpp"
#include <cctype>
#include <sstream>

namespace dgpp {

static bool parse_examine(const std::string& tok, ExamineSpec& xs) {
  // tok like: x/32xb
  if (!starts_with(tok, "x/")) return false;
  std::string rest = tok.substr(2);
  // parse number then format (xb/xw/xg)
  // simplest: digits then two chars, last two are 'x' + {b|w|g} OR exactly "xb" etc.
  // Accept e.g. 32xb, 8xg
  size_t i = 0;
  while (i < rest.size() && std::isdigit((unsigned char)rest[i])) i++;
  if (i == 0) return false;
  uint64_t count = 0;
  if (!parse_u64(rest.substr(0, i), count)) return false;
  std::string fmt = rest.substr(i);
  if (fmt == "xb") xs.unit = ExamineSpec::Unit::Byte;
  else if (fmt == "xw") xs.unit = ExamineSpec::Unit::Word4;
  else if (fmt == "xg") xs.unit = ExamineSpec::Unit::Word8;
  else return false;
  xs.count = count;
  return true;
}

static bool parse_hexbyte(const std::string& s, uint8_t& out) {
  if (s.size() != 2) return false;
  auto hexv = [](char c)->int {
    if (c >= '0' && c <= '9') return c - '0';
    if (c >= 'a' && c <= 'f') return 10 + (c - 'a');
    if (c >= 'A' && c <= 'F') return 10 + (c - 'A');
    return -1;
  };
  int hi = hexv(s[0]);
  int lo = hexv(s[1]);
  if (hi < 0 || lo < 0) return false;
  out = (uint8_t)((hi << 4) | lo);
  return true;
}

Command parse_command_line(const std::string& line) {
  Command c;
  c.raw = line;

  std::string t = trim(line);
  if (t.empty()) { c.kind = CmdKind::Unknown; return c; }

  auto toks = split_ws(t);
  if (toks.empty()) { c.kind = CmdKind::Unknown; return c; }

  const std::string& op = toks[0];
  c.args.assign(toks.begin() + 1, toks.end());

  if (op == "help" || op == "h") c.kind = CmdKind::Help;
  else if (op == "quit" || op == "q" || op == "exit") c.kind = CmdKind::Quit;
  else if (op == "launch") {
    c.kind = CmdKind::Launch;
    c.launch_argv = c.args;
  } else if (op == "attach") {
    c.kind = CmdKind::Attach;
    if (!c.args.empty()) {
      uint64_t pidv = 0;
      if (parse_u64(c.args[0], pidv)) c.attach_pid = (pid_t)pidv;
    }
  } else if (op == "detach") c.kind = CmdKind::Detach;
  else if (op == "continue" || op == "c") c.kind = CmdKind::Continue;
  else if (op == "interrupt") c.kind = CmdKind::Interrupt;
  else if (op == "step" || op == "si") c.kind = CmdKind::Step;
  else if (op == "next" || op == "ni") c.kind = CmdKind::Next;
  else if (op == "finish") c.kind = CmdKind::Finish;
  else if (op == "break" || op == "b") {
    c.kind = CmdKind::Break;
    if (!c.args.empty()) c.bp_spec = c.args[0];
  } else if (op == "clear") {
    c.kind = CmdKind::Clear;
    if (!c.args.empty()) c.clear_spec = c.args[0];
  } else if (op == "info" && c.args.size() >= 1 && c.args[0] == "break") {
    c.kind = CmdKind::InfoBreak;
  } else if (op == "regs") c.kind = CmdKind::Regs;
  else if (op == "setreg") {
    c.kind = CmdKind::SetReg;
    if (c.args.size() >= 2) {
      c.setreg_name = c.args[0];
      // rest is expression
      std::string expr;
      for (size_t i = 1; i < c.args.size(); i++) {
        if (i > 1) expr += " ";
        expr += c.args[i];
      }
      c.setreg_expr = expr;
    }
  } else if (op == "x" || starts_with(op, "x/")) {
    c.kind = CmdKind::Examine;
    ExamineSpec xs;
    if (op == "x") {
      // expect next token like /32xb? keep simple: require x/<count><fmt> in one token
      // If user typed "x/32xb", it comes as op already.
      // Here "x" means: use default count=16 byte and parse expr from args.
      xs.count = 16;
      xs.unit = ExamineSpec::Unit::Byte;
      if (!c.args.empty()) xs.expr = c.args[0];
    } else {
      if (parse_examine(op, xs)) {
        if (!c.args.empty()) xs.expr = c.args[0];
      }
    }
    c.xspec = xs;
  } else if (op == "memwrite") {
    c.kind = CmdKind::MemWrite;
    if (c.args.size() >= 2) {
      c.memwrite_addr_expr = c.args[0];
      for (size_t i = 1; i < c.args.size(); i++) {
        uint8_t b = 0;
        if (!parse_hexbyte(c.args[i], b)) { c.kind = CmdKind::Unknown; return c; }
        c.memwrite_bytes.push_back(b);
      }
    }
  } else if (op == "p" || op == "print" || op == "eval") {
    c.kind = CmdKind::Eval;
    std::string expr;
    for (size_t i = 0; i < c.args.size(); i++) {
      if (i) expr += " ";
      expr += c.args[i];
    }
    c.eval_expr = expr;
  } else if (op == "json") {
    if (c.args.size() >= 1 && c.args[0] == "on") c.kind = CmdKind::JsonOn;
    else if (c.args.size() >= 1 && c.args[0] == "off") c.kind = CmdKind::JsonOff;
    else c.kind = CmdKind::Unknown;
  } else if (op == "script") {
    c.kind = CmdKind::Script;
    if (!c.args.empty()) c.script_path = c.args[0];
  } else {
    c.kind = CmdKind::Unknown;
  }

  return c;
}

} // namespace dgpp
