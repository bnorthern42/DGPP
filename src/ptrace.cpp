// File: src/ptrace.cpp
#include "ptrace.hpp"
#include <cerrno>
#include <csignal>
#include <cstring>
#include <stdexcept>
#include <sys/ptrace.h>
#include <sys/types.h>
#include <sys/wait.h>
#include <unistd.h>

namespace dgpp {

std::string Ptrace::errno_str(const std::string& what) {
  return what + ": " + std::string(std::strerror(errno));
}

pid_t Ptrace::launch(const std::vector<std::string>& argv) {
  if (argv.empty()) throw std::runtime_error("launch: empty argv");

  pid_t pid = ::fork();
  if (pid < 0) throw std::runtime_error(errno_str("fork"));

  if (pid == 0) {
    if (::ptrace(PTRACE_TRACEME, 0, nullptr, nullptr) < 0) {
      _exit(127);
    }
    ::raise(SIGSTOP);

    std::vector<char*> cargv;
    cargv.reserve(argv.size() + 1);
    for (auto& s : argv) cargv.push_back(const_cast<char*>(s.c_str()));
    cargv.push_back(nullptr);

    ::execvp(cargv[0], cargv.data());
    _exit(127);
  }

  // parent: wait for SIGSTOP
  StopEvent ev = wait(pid);
  if (!ev.stopped) throw std::runtime_error("launch: expected initial stop");
  return pid;
}

void Ptrace::attach(pid_t pid) {
  if (::ptrace(PTRACE_ATTACH, pid, nullptr, nullptr) < 0)
    throw std::runtime_error(errno_str("ptrace(PTRACE_ATTACH)"));
  StopEvent ev = wait(pid);
  if (!ev.stopped) throw std::runtime_error("attach: expected stop");
}

void Ptrace::detach(pid_t pid) {
  if (::ptrace(PTRACE_DETACH, pid, nullptr, nullptr) < 0)
    throw std::runtime_error(errno_str("ptrace(PTRACE_DETACH)"));
}

void Ptrace::cont(pid_t pid, int sig) {
  if (::ptrace(PTRACE_CONT, pid, nullptr, (void*)(intptr_t)sig) < 0)
    throw std::runtime_error(errno_str("ptrace(PTRACE_CONT)"));
}

void Ptrace::singlestep(pid_t pid, int sig) {
  if (::ptrace(PTRACE_SINGLESTEP, pid, nullptr, (void*)(intptr_t)sig) < 0)
    throw std::runtime_error(errno_str("ptrace(PTRACE_SINGLESTEP)"));
}

void Ptrace::interrupt(pid_t pid) {
  if (::kill(pid, SIGINT) < 0) throw std::runtime_error(errno_str("kill(SIGINT)"));
}

StopEvent Ptrace::wait(pid_t pid) {
  int status = 0;
  pid_t r = ::waitpid(pid, &status, 0);
  if (r < 0) throw std::runtime_error(errno_str("waitpid"));

  StopEvent ev;
  if (WIFEXITED(status)) {
    ev.exited = true;
    ev.exit_code = WEXITSTATUS(status);
  } else if (WIFSIGNALED(status)) {
    ev.signaled = true;
    ev.term_sig = WTERMSIG(status);
  } else if (WIFSTOPPED(status)) {
    ev.stopped = true;
    ev.stop_sig = WSTOPSIG(status);
  }
  return ev;
}

user_regs_struct Ptrace::getregs(pid_t pid) {
  user_regs_struct regs{};
  if (::ptrace(PTRACE_GETREGS, pid, nullptr, &regs) < 0)
    throw std::runtime_error(errno_str("ptrace(PTRACE_GETREGS)"));
  return regs;
}

void Ptrace::setregs(pid_t pid, const user_regs_struct& regs) {
  if (::ptrace(PTRACE_SETREGS, pid, nullptr, (void*)&regs) < 0)
    throw std::runtime_error(errno_str("ptrace(PTRACE_SETREGS)"));
}

uint64_t Ptrace::read_u64(pid_t pid, uint64_t addr) {
  errno = 0;
  long v = ::ptrace(PTRACE_PEEKDATA, pid, (void*)addr, nullptr);
  if (v == -1 && errno != 0) throw std::runtime_error(errno_str("ptrace(PTRACE_PEEKDATA)"));
  return (uint64_t)(unsigned long)v;
}

void Ptrace::write_u64(pid_t pid, uint64_t addr, uint64_t v) {
  if (::ptrace(PTRACE_POKEDATA, pid, (void*)addr, (void*)v) < 0)
    throw std::runtime_error(errno_str("ptrace(PTRACE_POKEDATA)"));
}

std::vector<uint8_t> Ptrace::read_mem(pid_t pid, uint64_t addr, size_t n) {
  std::vector<uint8_t> out;
  out.resize(n);
  size_t i = 0;
  while (i < n) {
    uint64_t word = read_u64(pid, addr + i);
    size_t chunk = std::min<size_t>(sizeof(uint64_t), n - i);
    for (size_t b = 0; b < chunk; b++) out[i + b] = (uint8_t)((word >> (8 * b)) & 0xFF);
    i += chunk;
  }
  return out;
}

void Ptrace::write_mem(pid_t pid, uint64_t addr, const std::vector<uint8_t>& bytes) {
  size_t n = bytes.size();
  size_t i = 0;
  while (i < n) {
    size_t chunk = std::min<size_t>(sizeof(uint64_t), n - i);
    uint64_t word = 0;
    if (chunk != sizeof(uint64_t)) {
      // read-modify-write for partial word
      word = read_u64(pid, addr + i);
    }
    for (size_t b = 0; b < chunk; b++) {
      uint64_t mask = 0xFFULL << (8 * b);
      word = (word & ~mask) | ((uint64_t)bytes[i + b] << (8 * b));
    }
    write_u64(pid, addr + i, word);
    i += chunk;
  }
}

} // namespace dgpp
