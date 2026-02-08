// File: src/ptrace.hpp
#pragma once
#include <cstdint>
#include <string>
#include <sys/types.h>
#include <sys/user.h>
#include <vector>

namespace dgpp {

struct StopEvent {
  bool exited = false;
  int exit_code = 0;

  bool signaled = false;
  int term_sig = 0;

  bool stopped = false;
  int stop_sig = 0;
};

class Ptrace {
public:
  static pid_t launch(const std::vector<std::string>& argv);
  static void attach(pid_t pid);
  static void detach(pid_t pid);

  static void cont(pid_t pid, int sig = 0);
  static void singlestep(pid_t pid, int sig = 0);
  static void interrupt(pid_t pid); // send SIGINT

  static StopEvent wait(pid_t pid);

  static user_regs_struct getregs(pid_t pid);
  static void setregs(pid_t pid, const user_regs_struct& regs);

  static uint64_t read_u64(pid_t pid, uint64_t addr);
  static void write_u64(pid_t pid, uint64_t addr, uint64_t v);

  static std::vector<uint8_t> read_mem(pid_t pid, uint64_t addr, size_t n);
  static void write_mem(pid_t pid, uint64_t addr, const std::vector<uint8_t>& bytes);

  static std::string errno_str(const std::string& what);
};

} // namespace dgpp
