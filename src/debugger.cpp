// File: src/debugger.cpp
#include "debugger.hpp"
#include "expr.hpp"
#include "util.hpp"

#include <csignal>
#include <fstream>
#include <sstream>
#include <stdexcept>
#include <type_traits>

namespace dgpp {

static JsonObj jerr(const std::string& s) { return JsonObj{{"message", jstr(s)}}; }

Debugger::Debugger() {}

bool Debugger::json_mode() const { return json_mode_; }
void Debugger::set_json_mode(bool on) { json_mode_ = on; }

CommandResult Debugger::make_error(const std::string& cmd, const std::string& err) const {
  CommandResult r;
  r.ok = false;
  r.cmd = cmd;
  r.error = err;
  r.result = jnull();
  return r;
}

CommandResult Debugger::make_ok(const std::string& cmd, const JsonValue& result) const {
  CommandResult r;
  r.ok = true;
  r.cmd = cmd;
  r.error = "";
  r.result = result;
  return r;
}

bool Debugger::ensure_loaded_resolvers(std::string& err) {
  try {
    if (!elf_) elf_.emplace(target_.exe_path);
    target_.is_pie = elf_->is_pie();
    if (!dwarf_) dwarf_.emplace(target_.exe_path);
    return true;
  } catch (const std::exception& e) {
    err = e.what();
    return false;
  }
}

bool Debugger::refresh_target_maps(std::string& err) {
  try {
    target_.exe_path = proc_exe_path(target_.pid);
    target_.exe_base = find_exe_base_from_maps(target_.pid, target_.exe_path);
    return true;
  } catch (const std::exception& e) {
    err = e.what();
    return false;
  }
}

CommandResult Debugger::cmd_help() {
  JsonObj o;
  o["commands"] = jarr(JsonArr{
    jstr("launch <prog> [args...]"),
    jstr("attach <pid>"),
    jstr("detach"),
    jstr("break <sym|file:line|addr>"),
    jstr("clear <sym|file:line|addr>"),
    jstr("info break"),
    jstr("continue | c"),
    jstr("interrupt"),
    jstr("step | si"),
    jstr("next | ni"),
    jstr("finish"),
    jstr("bt"),
    jstr("regs"),
    jstr("setreg <reg> <expr>"),
    jstr("x/<N><xb|xw|xg> <expr>"),
    jstr("memwrite <addr_expr> <hexbyte>..."),
    jstr("eval <expr>"),
    jstr("json on|off"),
    jstr("script <file>"),
    jstr("quit")
  });
  return make_ok("help", o);
}

CommandResult Debugger::cmd_launch(const std::vector<std::string>& argv) {
  if (argv.empty()) return make_error("launch", "usage: launch <prog> [args...]");
  try {
    // Always reset per-launch state that depends on target image.
    elf_.reset();
    dwarf_.reset();
    bpm_ = BreakpointManager{};

    pid_t pid = Ptrace::launch(argv);
    target_.pid = pid;

    // At this point, many implementations stop the child BEFORE execve()
    // (child still has the debugger's image). Do NOT read /proc/<pid>/exe yet.
    // Instead, continue once and wait for the next stop which will typically
    // occur at/after exec into the target program (dynamic linker trap, etc).
    state_ = SessionState::Stopped;

    try {
      Ptrace::cont(target_.pid);
      state_ = SessionState::Running;

      StopEvent ev = Ptrace::wait(target_.pid);

      if (ev.exited) {
        state_ = SessionState::Exited;
        JsonObj o;
        o["event"] = jstr("exited");
        o["pid"] = juint((uint64_t)target_.pid);
        o["exit_code"] = jint(ev.exit_code);
        return make_ok("launch", o);
      }

      if (ev.signaled) {
        state_ = SessionState::Exited;
        JsonObj o;
        o["event"] = jstr("signaled");
        o["pid"] = juint((uint64_t)target_.pid);
        o["signal"] = jint(ev.term_sig);
        return make_ok("launch", o);
      }

      // stopped (expected): now we should be in/after exec target image
      state_ = SessionState::Stopped;
    } catch (const std::exception& e) {
      return make_error("launch", std::string("launch wait failed: ") + e.what());
    }

    // Now the child should have exec'd; refresh maps and load resolvers for the REAL target.
    std::string err;
    if (!refresh_target_maps(err)) return make_error("launch", err);
    if (!ensure_loaded_resolvers(err)) return make_error("launch", err);

    JsonObj o;
    o["pid"] = juint((uint64_t)pid);
    o["exe"] = jstr(target_.exe_path);
    o["base"] = jstr(hex_u64(target_.exe_base));
    o["pie"] = jbool(target_.is_pie);
    o["event"] = jstr("stopped");
    o["reason"] = jstr("launch_stop");
    return make_ok("launch", o);
  } catch (const std::exception& e) {
    return make_error("launch", e.what());
  }
}

CommandResult Debugger::cmd_attach(pid_t pid) {
  if (pid <= 0) return make_error("attach", "usage: attach <pid>");
  try {
    // Reset per-session resolver state.
    elf_.reset();
    dwarf_.reset();
    bpm_ = BreakpointManager{};

    Ptrace::attach(pid);
    target_.pid = pid;

    std::string err;
    if (!refresh_target_maps(err)) return make_error("attach", err);
    if (!ensure_loaded_resolvers(err)) return make_error("attach", err);

    state_ = SessionState::Stopped;

    JsonObj o;
    o["pid"] = juint((uint64_t)pid);
    o["exe"] = jstr(target_.exe_path);
    o["base"] = jstr(hex_u64(target_.exe_base));
    o["pie"] = jbool(target_.is_pie);
    o["event"] = jstr("stopped");
    o["reason"] = jstr("attach_stop");
    return make_ok("attach", o);
  } catch (const std::exception& e) {
    return make_error("attach", e.what());
  }
}

CommandResult Debugger::cmd_detach() {
  if (state_ == SessionState::Idle) return make_error("detach", "no active session");
  try {
    Ptrace::detach(target_.pid);
    state_ = SessionState::Idle;
    target_ = TargetInfo{};
    elf_.reset();
    dwarf_.reset();
    bpm_ = BreakpointManager{};
    return make_ok("detach", JsonObj{{"event", jstr("detached")}});
  } catch (const std::exception& e) {
    return make_error("detach", e.what());
  }
}

CommandResult Debugger::wait_and_report_stop(const std::string& cmdname) {
  try {
    StopEvent ev = Ptrace::wait(target_.pid);

    if (ev.exited) {
      state_ = SessionState::Exited;
      JsonObj o;
      o["event"] = jstr("exited");
      o["pid"] = juint((uint64_t)target_.pid);
      o["exit_code"] = jint(ev.exit_code);
      return make_ok(cmdname, o);
    }

    if (ev.signaled) {
      state_ = SessionState::Exited;
      JsonObj o;
      o["event"] = jstr("signaled");
      o["pid"] = juint((uint64_t)target_.pid);
      o["signal"] = jint(ev.term_sig);
      return make_ok(cmdname, o);
    }

    if (!ev.stopped) {
      state_ = SessionState::Stopped;
      return make_ok(cmdname, JsonObj{{"event", jstr("stopped")}, {"reason", jstr("unknown")}});
    }

    state_ = SessionState::Stopped;

    // Handle SIGTRAP breakpoints
    bool bp_hit = false;
    uint64_t bp_addr = 0;
    if (ev.stop_sig == SIGTRAP) {
      bp_hit = bpm_.handle_sigtrap(target_.pid, bp_addr);
    }

    auto regs = Ptrace::getregs(target_.pid);
    SourceLocation loc = resolve_location(regs.rip);

    JsonObj o;
    o["event"] = jstr("stopped");
    o["pid"] = juint((uint64_t)target_.pid);
    o["signal"] = jint(ev.stop_sig);
    if (bp_hit) {
      o["reason"] = jstr("breakpoint");
      o["bp_addr"] = jstr(hex_u64(bp_addr));
    } else {
      o["reason"] = jstr(ev.stop_sig == SIGTRAP ? "trap" : "signal");
    }
    o["rip"] = jstr(hex_u64(regs.rip));

    JsonObj lo;
    if (!loc.function.empty()) lo["function"] = jstr(loc.function);
    if (!loc.file.empty()) lo["file"] = jstr(loc.file);
    if (loc.line > 0) lo["line"] = jint(loc.line);
    if (!lo.empty()) o["location"] = lo;

    // Remove temporary breakpoint if we stopped at it
    if (bp_hit) {
      auto* bp = bpm_.get(bp_addr);
      if (bp && bp->temporary) {
        bpm_.remove(target_.pid, bp_addr);
      }
    }

    return make_ok(cmdname, o);
  } catch (const std::exception& e) {
    return make_error(cmdname, e.what());
  }
}

CommandResult Debugger::cmd_continue() {
  if (state_ != SessionState::Stopped) return make_error("continue", "not stopped");
  try {
    // If currently at a breakpoint address, ensure we can continue cleanly.
    bpm_.step_over_if_at_breakpoint(target_.pid);

    Ptrace::cont(target_.pid);
    state_ = SessionState::Running;
    return wait_and_report_stop("continue");
  } catch (const std::exception& e) {
    return make_error("continue", e.what());
  }
}

CommandResult Debugger::cmd_interrupt() {
  if (state_ != SessionState::Running) return make_error("interrupt", "not running");
  try {
    Ptrace::interrupt(target_.pid);
    return wait_and_report_stop("interrupt");
  } catch (const std::exception& e) {
    return make_error("interrupt", e.what());
  }
}

CommandResult Debugger::cmd_step() {
  if (state_ != SessionState::Stopped) return make_error("step", "not stopped");
  try {
    Ptrace::singlestep(target_.pid);
    state_ = SessionState::Running;
    return wait_and_report_stop("step");
  } catch (const std::exception& e) {
    return make_error("step", e.what());
  }
}

CommandResult Debugger::cmd_next() {
  if (state_ != SessionState::Stopped) return make_error("next", "not stopped");
  // Best-effort: set temp bp at next source line address.
  try {
    std::string err;
    if (!ensure_loaded_resolvers(err)) return make_error("next", err);

    auto regs = Ptrace::getregs(target_.pid);
    SourceLocation cur = resolve_location(regs.rip);

    uint64_t next_addr = 0;
    bool set_temp = false;
    if (dwarf_ && dwarf_->available() && !cur.file.empty() && cur.line > 0) {
      // naive: request line+1 in same file
      if (dwarf_->line_to_addr(cur.file, cur.line + 1, target_.exe_base, target_.is_pie, next_addr)) {
        if (next_addr != 0 && next_addr != regs.rip) {
          bpm_.add(target_.pid, next_addr, "next_temp", true);
          set_temp = true;
        }
      }
    }

    if (set_temp) {
      Ptrace::cont(target_.pid);
      state_ = SessionState::Running;
      return wait_and_report_stop("next");
    }

    // fallback: single-step
    Ptrace::singlestep(target_.pid);
    state_ = SessionState::Running;
    return wait_and_report_stop("next");
  } catch (const std::exception& e) {
    return make_error("next", e.what());
  }
}

CommandResult Debugger::cmd_finish() {
  if (state_ != SessionState::Stopped) return make_error("finish", "not stopped");
  try {
    auto regs = Ptrace::getregs(target_.pid);
    uint64_t rbp = regs.rbp;
    if (rbp == 0) {
      // fallback: continue
      Ptrace::cont(target_.pid);
      state_ = SessionState::Running;
      return wait_and_report_stop("finish");
    }
    // return addr at [rbp+8]
    uint64_t ret = memread_u64(rbp + 8);
    if (ret == 0) {
      Ptrace::cont(target_.pid);
      state_ = SessionState::Running;
      return wait_and_report_stop("finish");
    }
    bpm_.add(target_.pid, ret, "finish_temp", true);
    Ptrace::cont(target_.pid);
    state_ = SessionState::Running;
    return wait_and_report_stop("finish");
  } catch (const std::exception& e) {
    return make_error("finish", e.what());
  }
}

static bool parse_file_line_spec(const std::string& spec, std::string& file, int& line) {
  auto pos = spec.rfind(':');
  if (pos == std::string::npos) return false;
  file = spec.substr(0, pos);
  std::string ls = spec.substr(pos + 1);
  int64_t l = 0;
  if (!parse_i64(ls, l)) return false;
  line = (int)l;
  return !file.empty() && line > 0;
}

bool Debugger::resolve_break_spec_to_addr(const std::string& spec, uint64_t& out_addr, std::string& out_norm, std::string& err) {
  out_norm = spec;
  uint64_t addr = 0;
  if (parse_u64(spec, addr)) {
    out_addr = addr;
    return true;
  }

  std::string file;
  int line = 0;
  if (parse_file_line_spec(spec, file, line)) {
    if (!dwarf_ || !dwarf_->available()) {
      err = "DWARF not available (install libdwarf) for file:line breakpoints";
      return false;
    }
    uint64_t a = 0;
    if (!dwarf_->line_to_addr(file, line, target_.exe_base, target_.is_pie, a)) {
      err = "failed to resolve file:line via DWARF: " + spec;
      return false;
    }
    out_addr = a;
    out_norm = file + ":" + std::to_string(line);
    return true;
  }

  // treat as symbol
  if (!elf_) { err = "ELF not loaded"; return false; }
  uint64_t rt = 0;
  if (!elf_->resolve_runtime_addr(spec, target_.exe_base, rt)) {
    err = "failed to resolve symbol: " + spec;
    return false;
  }
  out_addr = rt;
  return true;
}

CommandResult Debugger::cmd_break(const std::string& spec) {
  if (state_ == SessionState::Idle) return make_error("break", "no active session (launch/attach first)");
  if (state_ != SessionState::Stopped) return make_error("break", "must be stopped to set breakpoints");
  try {
    std::string err;
    if (!ensure_loaded_resolvers(err)) return make_error("break", err);

    uint64_t addr = 0;
    std::string norm;
    if (!resolve_break_spec_to_addr(spec, addr, norm, err)) return make_error("break", err);

    bpm_.add(target_.pid, addr, norm, false);

    JsonObj o;
    o["addr"] = jstr(hex_u64(addr));
    o["enabled"] = jbool(true);
    o["temporary"] = jbool(false);
    o["spec"] = jstr(norm);
    return make_ok("break", o);
  } catch (const std::exception& e) {
    return make_error("break", e.what());
  }
}

CommandResult Debugger::cmd_clear(const std::string& spec) {
  if (state_ == SessionState::Idle) return make_error("clear", "no active session");
  if (state_ != SessionState::Stopped) return make_error("clear", "must be stopped");
  try {
    std::string err;
    uint64_t addr = 0;
    std::string norm;
    if (!ensure_loaded_resolvers(err)) return make_error("clear", err);
    if (!resolve_break_spec_to_addr(spec, addr, norm, err)) return make_error("clear", err);

    bpm_.remove(target_.pid, addr);
    return make_ok("clear", JsonObj{{"addr", jstr(hex_u64(addr))}});
  } catch (const std::exception& e) {
    return make_error("clear", e.what());
  }
}

CommandResult Debugger::cmd_info_break() {
  JsonArr arr;
  for (const auto& kv : bpm_.all()) {
    const auto& bp = kv.second;
    JsonObj o;
    o["addr"] = jstr(hex_u64(bp.addr));
    o["enabled"] = jbool(bp.enabled);
    o["temporary"] = jbool(bp.temporary);
    o["spec"] = jstr(bp.spec);
    arr.push_back(o);
  }
  return make_ok("info break", JsonObj{{"breakpoints", arr}});
}

CommandResult Debugger::cmd_regs() {
  if (state_ != SessionState::Stopped) return make_error("regs", "not stopped");
  try {
    auto r = Ptrace::getregs(target_.pid);
    JsonObj regs;
    regs["rip"] = jstr(hex_u64(r.rip));
    regs["rax"] = jstr(hex_u64(r.rax));
    regs["rbx"] = jstr(hex_u64(r.rbx));
    regs["rcx"] = jstr(hex_u64(r.rcx));
    regs["rdx"] = jstr(hex_u64(r.rdx));
    regs["rsi"] = jstr(hex_u64(r.rsi));
    regs["rdi"] = jstr(hex_u64(r.rdi));
    regs["rbp"] = jstr(hex_u64(r.rbp));
    regs["rsp"] = jstr(hex_u64(r.rsp));
    regs["r8"]  = jstr(hex_u64(r.r8));
    regs["r9"]  = jstr(hex_u64(r.r9));
    regs["r10"] = jstr(hex_u64(r.r10));
    regs["r11"] = jstr(hex_u64(r.r11));
    regs["r12"] = jstr(hex_u64(r.r12));
    regs["r13"] = jstr(hex_u64(r.r13));
    regs["r14"] = jstr(hex_u64(r.r14));
    regs["r15"] = jstr(hex_u64(r.r15));
    regs["rflags"] = jstr(hex_u64(r.eflags));
    return make_ok("regs", JsonObj{{"regs", regs}});
  } catch (const std::exception& e) {
    return make_error("regs", e.what());
  }
}

uint64_t Debugger::memread_cb(void* user, uint64_t addr) {
  return ((Debugger*)user)->memread_u64(addr);
}

uint64_t Debugger::memread_u64(uint64_t addr) {
  return Ptrace::read_u64(target_.pid, addr);
}

CommandResult Debugger::cmd_setreg(const std::string& name, const std::string& expr) {
  if (state_ != SessionState::Stopped) return make_error("setreg", "not stopped");
  try {
    auto r = Ptrace::getregs(target_.pid);
    uint64_t v = 0;
    std::string err;
    if (!ExprEval::eval_u64(expr, r, &Debugger::memread_cb, this, v, err)) {
      return make_error("setreg", "expr: " + err);
    }

    auto set = [&](auto& ref) {
      using T = std::remove_reference_t<decltype(ref)>;
      ref = static_cast<T>(v);
    };

    if      (name == "rax") set(r.rax);
    else if (name == "rbx") set(r.rbx);
    else if (name == "rcx") set(r.rcx);
    else if (name == "rdx") set(r.rdx);
    else if (name == "rsi") set(r.rsi);
    else if (name == "rdi") set(r.rdi);
    else if (name == "rbp") set(r.rbp);
    else if (name == "rsp") set(r.rsp);
    else if (name == "r8")  set(r.r8);
    else if (name == "r9")  set(r.r9);
    else if (name == "r10") set(r.r10);
    else if (name == "r11") set(r.r11);
    else if (name == "r12") set(r.r12);
    else if (name == "r13") set(r.r13);
    else if (name == "r14") set(r.r14);
    else if (name == "r15") set(r.r15);
    else if (name == "rip") set(r.rip);
    else return make_error("setreg", "unknown reg: " + name);

    Ptrace::setregs(target_.pid, r);
    return make_ok("setreg", JsonObj{{"reg", jstr(name)}, {"value", jstr(hex_u64(v))}});
  } catch (const std::exception& e) {
    return make_error("setreg", e.what());
  }
}

CommandResult Debugger::cmd_examine(const ExamineSpec& xs) {
  if (state_ != SessionState::Stopped) return make_error("x", "not stopped");
  try {
    auto regs = Ptrace::getregs(target_.pid);
    uint64_t addr = 0;
    std::string err;
    if (!ExprEval::eval_u64(xs.expr, regs, &Debugger::memread_cb, this, addr, err)) {
      return make_error("x", "expr: " + err);
    }

    size_t unit = 1;
    std::string unit_name = "byte";
    if (xs.unit == ExamineSpec::Unit::Word4) { unit = 4; unit_name = "word4"; }
    if (xs.unit == ExamineSpec::Unit::Word8) { unit = 8; unit_name = "word8"; }

    size_t nbytes = (size_t)xs.count * unit;
    auto data = Ptrace::read_mem(target_.pid, addr, nbytes);

    JsonArr hexbytes;
    hexbytes.reserve(data.size());
    static const char* hexd = "0123456789abcdef";
    for (uint8_t b : data) {
      std::string s;
      s.push_back(hexd[(b >> 4) & 0xF]);
      s.push_back(hexd[b & 0xF]);
      hexbytes.push_back(jstr(s));
    }

    JsonObj o;
    o["addr"] = jstr(hex_u64(addr));
    o["unit"] = jstr(unit_name);
    o["count"] = juint(xs.count);
    o["data_hex"] = hexbytes;
    return make_ok("x", o);
  } catch (const std::exception& e) {
    return make_error("x", e.what());
  }
}

CommandResult Debugger::cmd_memwrite(const std::string& addr_expr, const std::vector<uint8_t>& bytes) {
  if (state_ != SessionState::Stopped) return make_error("memwrite", "not stopped");
  try {
    auto regs = Ptrace::getregs(target_.pid);
    uint64_t addr = 0;
    std::string err;
    if (!ExprEval::eval_u64(addr_expr, regs, &Debugger::memread_cb, this, addr, err)) {
      return make_error("memwrite", "expr: " + err);
    }
    Ptrace::write_mem(target_.pid, addr, bytes);
    return make_ok("memwrite", JsonObj{{"addr", jstr(hex_u64(addr))}, {"n", juint(bytes.size())}});
  } catch (const std::exception& e) {
    return make_error("memwrite", e.what());
  }
}

CommandResult Debugger::cmd_eval(const std::string& expr) {
  if (state_ != SessionState::Stopped) return make_error("eval", "not stopped");
  try {
    auto regs = Ptrace::getregs(target_.pid);
    uint64_t v = 0;
    std::string err;
    if (!ExprEval::eval_u64(expr, regs, &Debugger::memread_cb, this, v, err)) {
      return make_error("eval", "expr: " + err);
    }
    JsonObj o;
    o["value"] = jstr(hex_u64(v));
    o["value_dec"] = jstr(std::to_string(v));
    return make_ok("eval", o);
  } catch (const std::exception& e) {
    return make_error("eval", e.what());
  }
}

SourceLocation Debugger::resolve_location(uint64_t rip) {
  SourceLocation loc;
  loc.addr = rip;

  // Function from ELF
  if (elf_) {
    std::string fn;
    uint64_t symstart = 0;
    if (elf_->resolve_symbol_by_addr(rip, target_.exe_base, fn, symstart)) {
      loc.function = fn;
    }
  }

  // file:line from DWARF
  if (dwarf_ && dwarf_->available()) {
    SourceLocation dl;
    if (dwarf_->addr_to_line(rip, target_.exe_base, target_.is_pie, dl)) {
      loc.file = dl.file;
      loc.line = dl.line;
      if (loc.function.empty()) loc.function = dl.function;
    }
  }

  return loc;
}

CommandResult Debugger::cmd_bt() {
  if (state_ != SessionState::Stopped) return make_error("bt", "not stopped");
  try {
    auto regs = Ptrace::getregs(target_.pid);
    uint64_t rbp = regs.rbp;
    uint64_t rip = regs.rip;

    JsonArr frames;
    // frame 0 = current
    {
      SourceLocation loc = resolve_location(rip);
      JsonObj f;
      f["idx"] = jint(0);
      f["rip"] = jstr(hex_u64(rip));
      if (!loc.function.empty()) f["function"] = jstr(loc.function);
      if (!loc.file.empty()) f["file"] = jstr(loc.file);
      if (loc.line > 0) f["line"] = jint(loc.line);
      frames.push_back(f);
    }

    // walk rbp chain
    for (int i = 1; i < 64; i++) {
      if (rbp == 0) break;
      uint64_t next_rbp = 0;
      uint64_t ret = 0;
      try {
        next_rbp = Ptrace::read_u64(target_.pid, rbp);
        ret = Ptrace::read_u64(target_.pid, rbp + 8);
      } catch (...) {
        break;
      }
      if (ret == 0) break;

      SourceLocation loc = resolve_location(ret - 1);

      JsonObj f;
      f["idx"] = jint(i);
      f["rip"] = jstr(hex_u64(ret));
      if (!loc.function.empty()) f["function"] = jstr(loc.function);
      if (!loc.file.empty()) f["file"] = jstr(loc.file);
      if (loc.line > 0) f["line"] = jint(loc.line);
      frames.push_back(f);

      if (next_rbp <= rbp) break;
      rbp = next_rbp;
    }

    return make_ok("bt", JsonObj{{"frames", frames}});
  } catch (const std::exception& e) {
    return make_error("bt", e.what());
  }
}

CommandResult Debugger::run_script_file(const std::string& path) {
  std::ifstream ifs(path);
  if (!ifs) return make_error("script", "failed to open script: " + path);

  std::string line;
  JsonArr results;
  while (std::getline(ifs, line)) {
    std::string t = trim(line);
    if (t.empty() || starts_with(t, "#")) continue;
    Command c = parse_command_line(t);
    CommandResult r = execute(c);

    JsonObj jr;
    jr["ok"] = jbool(r.ok);
    jr["cmd"] = jstr(r.cmd);
    jr["result"] = r.result;
    jr["error"] = r.ok ? jnull() : jstr(r.error);
    results.push_back(jr);

    if (c.kind == CmdKind::Quit) break;
  }

  return make_ok("script", JsonObj{{"path", jstr(path)}, {"results", results}});
}

CommandResult Debugger::execute(const Command& c) {
  switch (c.kind) {
    case CmdKind::Help: return cmd_help();
    case CmdKind::Quit: return make_ok("quit", JsonObj{{"event", jstr("quit")}});
    case CmdKind::Launch: return cmd_launch(c.launch_argv);
    case CmdKind::Attach: return cmd_attach(c.attach_pid);
    case CmdKind::Detach: return cmd_detach();
    case CmdKind::Continue: return cmd_continue();
    case CmdKind::Interrupt: return cmd_interrupt();
    case CmdKind::Step: return cmd_step();
    case CmdKind::Next: return cmd_next();
    case CmdKind::Finish: return cmd_finish();
    case CmdKind::Break: return cmd_break(c.bp_spec);
    case CmdKind::Clear: return cmd_clear(c.clear_spec);
    case CmdKind::InfoBreak: return cmd_info_break();
    case CmdKind::Regs: return cmd_regs();
    case CmdKind::SetReg: return cmd_setreg(c.setreg_name, c.setreg_expr);
    case CmdKind::Examine: return cmd_examine(c.xspec);
    case CmdKind::MemWrite: return cmd_memwrite(c.memwrite_addr_expr, c.memwrite_bytes);
    case CmdKind::Eval: return cmd_eval(c.eval_expr);
    case CmdKind::JsonOn: json_mode_ = true; return make_ok("json", JsonObj{{"enabled", jbool(true)}});
    case CmdKind::JsonOff: json_mode_ = false; return make_ok("json", JsonObj{{"enabled", jbool(false)}});
    case CmdKind::Script: return run_script_file(c.script_path);
    default:
      // extra: allow "bt" as unknown -> treat by raw
      if (trim(c.raw) == "bt") return cmd_bt();
      return make_error("unknown", "unknown command");
  }
}

} // namespace dgpp
