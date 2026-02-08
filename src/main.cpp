// File: src/main.cpp
#include "debugger.hpp"
#include "commands.hpp"
#include "json.hpp"
#include "line_edit.hpp"
#include "util.hpp"

#include <iostream>
#include <sstream>
#include <string>
#include <vector>

namespace dgpp {

static JsonObj make_envelope(const CommandResult& r) {
  JsonObj o;
  o["ok"] = jbool(r.ok);
  o["cmd"] = jstr(r.cmd);
  o["result"] = r.result;
  o["error"] = r.ok ? jnull() : jstr(r.error);
  return o;
}

static int64_t as_i64(const JsonValue& v, int64_t fallback = 0) {
  if (auto p = std::get_if<JsonInt>(&v)) return p->v;
  if (auto p = std::get_if<JsonUInt>(&v)) return (int64_t)p->v;
  if (auto p = std::get_if<JsonNum>(&v)) return (int64_t)p->v;
  return fallback;
}

static uint64_t as_u64(const JsonValue& v, uint64_t fallback = 0) {
  if (auto p = std::get_if<JsonUInt>(&v)) return p->v;
  if (auto p = std::get_if<JsonInt>(&v)) return (uint64_t)p->v;
  if (auto p = std::get_if<JsonNum>(&v)) return (uint64_t)p->v;
  return fallback;
}

static std::string as_str(const JsonValue& v, const std::string& fallback = {}) {
  if (auto p = std::get_if<JsonStr>(&v)) return *p;
  return fallback;
}

static bool as_bool(const JsonValue& v, bool fallback = false) {
  if (auto p = std::get_if<JsonBool>(&v)) return *p;
  return fallback;
}

// Text-mode printer (kept simple, but covers the common commands cleanly).
static void print_text(const CommandResult& r) {
  if (!r.ok) {
    std::cout << r.cmd << ": " << r.error << "\n";
    return;
  }

  // If result is not an object, just stringify it.
  const JsonObj* obj = std::get_if<JsonObj>(&r.result);
  if (!obj) {
    std::cout << json_stringify(r.result) << "\n";
    return;
  }

  const JsonObj& o = *obj;

  if (r.cmd == "help") {
    auto it = o.find("commands");
    if (it != o.end()) {
      if (auto arr = std::get_if<JsonArr>(&it->second)) {
        for (const auto& c : *arr) std::cout << "  " << as_str(c) << "\n";
        return;
      }
    }
    std::cout << json_stringify(r.result) << "\n";
    return;
  }

  if (r.cmd == "regs") {
    auto it = o.find("regs");
    if (it != o.end()) {
      if (auto ro = std::get_if<JsonObj>(&it->second)) {
        for (const auto& kv : *ro) {
          std::cout << kv.first << " = " << as_str(kv.second) << "\n";
        }
        return;
      }
    }
    std::cout << json_stringify(r.result) << "\n";
    return;
  }

  if (r.cmd == "bt") {
    auto it = o.find("frames");
    if (it != o.end()) {
      if (auto arr = std::get_if<JsonArr>(&it->second)) {
        for (const auto& fv : *arr) {
          const JsonObj* f = std::get_if<JsonObj>(&fv);
          if (!f) continue;

          int idx = (int)as_i64(f->at("idx"), 0);
          std::string rip = f->count("rip") ? as_str(f->at("rip")) : "";
          std::cout << "#" << idx << " " << rip;

          if (f->count("function")) std::cout << " in " << as_str(f->at("function"));
          if (f->count("file")) {
            std::cout << " at " << as_str(f->at("file"));
            if (f->count("line")) std::cout << ":" << (int)as_i64(f->at("line"), 0);
          }
          std::cout << "\n";
        }
        return;
      }
    }
    std::cout << json_stringify(r.result) << "\n";
    return;
  }

  if (r.cmd == "x") {
    std::string addr = o.count("addr") ? as_str(o.at("addr")) : "";
    std::string unit = o.count("unit") ? as_str(o.at("unit")) : "";
    uint64_t count = o.count("count") ? as_u64(o.at("count"), 0) : 0;

    std::cout << addr << " (" << unit << " x" << count << ")\n";
    auto it = o.find("data_hex");
    if (it != o.end()) {
      if (auto arr = std::get_if<JsonArr>(&it->second)) {
        for (size_t i = 0; i < arr->size(); i++) {
          std::cout << as_str((*arr)[i]);
          if (i + 1 != arr->size()) std::cout << " ";
        }
        std::cout << "\n";
        return;
      }
    }
    std::cout << json_stringify(r.result) << "\n";
    return;
  }

  // Default: print the JSON result in one line.
  std::cout << json_stringify(r.result) << "\n";
}

static void print_result(Debugger& dbg, const CommandResult& r) {
  if (dbg.json_mode()) {
    std::cout << json_stringify(make_envelope(r)) << "\n";
  } else {
    print_text(r);
  }
}

static std::string join_args(int argc, char** argv, int start) {
  std::ostringstream oss;
  for (int i = start; i < argc; i++) {
    if (i != start) oss << ' ';
    oss << argv[i];
  }
  return oss.str();
}

static bool run_one_command_line(Debugger& dbg, const std::string& line) {
  Command c = parse_command_line(line);
  CommandResult r = dbg.execute(c);
  print_result(dbg, r);
  return c.kind != CmdKind::Quit;
}

} // namespace dgpp

int main(int argc, char** argv) {
  using namespace dgpp;

  Debugger dbg;

  // If invoked as:
  //   dgpp -- <prog> [args...]
  // treat it as: launch <prog> [args...]
  //
  // If invoked as:
  //   dgpp <command...>
  // treat argv[1..] as a single command line and run it once before REPL.
  if (argc >= 2) {
    if (std::string(argv[1]) == "--") {
      if (argc >= 3) {
        std::ostringstream oss;
        oss << "launch";
        for (int i = 2; i < argc; i++) oss << " " << argv[i];
        (void)run_one_command_line(dbg, oss.str());
      }
    } else {
      (void)run_one_command_line(dbg, join_args(argc, argv, 1));
    }
  }

  std::vector<std::string> history;
  for (;;) {
    std::string line;

    // IMPORTANT: read_line_with_history prints the prompt itself.
    if (!read_line_with_history("dgpp> ", line, history)) {
      break; // EOF (Ctrl-D on empty line)
    }

    std::string t = trim(line);
    if (t.empty()) continue;

    Command c = parse_command_line(t);
    CommandResult r = dbg.execute(c);
    print_result(dbg, r);

    if (c.kind == CmdKind::Quit) break;
  }

  return 0;
}
