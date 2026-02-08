// File: src/util.cpp
#include "util.hpp"
#include <algorithm>
#include <cerrno>
#include <cctype>
#include <cstring>
#include <fstream>
#include <sstream>
#include <stdexcept>
#include <sys/stat.h>
#include <unistd.h>

namespace dgpp {

std::string hex_u64(uint64_t v) {
  std::ostringstream oss;
  oss << "0x" << std::hex << v;
  return oss.str();
}

std::string trim(const std::string& s) {
  size_t b = 0;
  while (b < s.size() && std::isspace((unsigned char)s[b])) b++;
  size_t e = s.size();
  while (e > b && std::isspace((unsigned char)s[e - 1])) e--;
  return s.substr(b, e - b);
}

std::vector<std::string> split_ws(const std::string& s) {
  std::vector<std::string> out;
  std::istringstream iss(s);
  std::string tok;
  while (iss >> tok) out.push_back(tok);
  return out;
}

bool starts_with(const std::string& s, const std::string& p) {
  return s.size() >= p.size() && std::equal(p.begin(), p.end(), s.begin());
}

bool parse_u64(const std::string& s, uint64_t& out) {
  std::string t = trim(s);
  if (t.empty()) return false;
  char* end = nullptr;
  errno = 0;
  unsigned long long v = 0;
  int base = 10;
  if (t.size() > 2 && t[0] == '0' && (t[1] == 'x' || t[1] == 'X')) base = 16;
  v = std::strtoull(t.c_str(), &end, base);
  if (errno != 0 || end == t.c_str() || *end != '\0') return false;
  out = (uint64_t)v;
  return true;
}

bool parse_i64(const std::string& s, int64_t& out) {
  std::string t = trim(s);
  if (t.empty()) return false;
  char* end = nullptr;
  errno = 0;
  long long v = std::strtoll(t.c_str(), &end, 10);
  if (errno != 0 || end == t.c_str() || *end != '\0') return false;
  out = (int64_t)v;
  return true;
}

std::string read_file_all(const std::string& path) {
  std::ifstream ifs(path, std::ios::binary);
  if (!ifs) throw std::runtime_error("failed to open file: " + path);
  std::ostringstream oss;
  oss << ifs.rdbuf();
  return oss.str();
}

bool file_exists(const std::string& path) {
  struct stat st;
  return ::stat(path.c_str(), &st) == 0;
}

std::string proc_exe_path(pid_t pid) {
  std::string link = "/proc/" + std::to_string(pid) + "/exe";
  std::vector<char> buf(4096);
  ssize_t n = ::readlink(link.c_str(), buf.data(), buf.size() - 1);
  if (n < 0) throw std::runtime_error("readlink(" + link + "): " + std::string(std::strerror(errno)));
  buf[(size_t)n] = 0;
  return std::string(buf.data());
}

std::string proc_maps(pid_t pid) {
  return read_file_all("/proc/" + std::to_string(pid) + "/maps");
}

uint64_t align_down(uint64_t v, uint64_t a) {
  return v & ~(a - 1);
}

std::string path_basename(const std::string& p) {
  auto pos = p.find_last_of('/');
  if (pos == std::string::npos) return p;
  return p.substr(pos + 1);
}

// Find the first executable mapping that corresponds to exe_path; use its start as base.
// Works well for typical PIE where file offset is 0 for the text mapping; if not, still usable.
uint64_t find_exe_base_from_maps(pid_t pid, const std::string& exe_path) {
  std::string maps = proc_maps(pid);
  std::istringstream iss(maps);
  std::string line;
  while (std::getline(iss, line)) {
    // format:
    // start-end perms offset dev inode pathname
    // 55f...-55f... r-xp 00000000 ... /path/to/exe
    std::istringstream ls(line);
    std::string range, perms, offset, dev, inode;
    std::string path;
    if (!(ls >> range >> perms >> offset >> dev >> inode)) continue;
    std::getline(ls, path);
    path = trim(path);
    if (path.empty()) continue;
    if (path != exe_path) continue;
    if (perms.size() >= 3 && perms[0] == 'r' && perms[2] == 'x') {
      auto dash = range.find('-');
      if (dash == std::string::npos) continue;
      uint64_t start = 0;
      if (!parse_u64("0x" + range.substr(0, dash), start)) continue;
      return start;
    }
  }

  // Fallback: any mapping for exe_path.
  std::istringstream iss2(maps);
  while (std::getline(iss2, line)) {
    std::istringstream ls(line);
    std::string range, perms, offset, dev, inode;
    std::string path;
    if (!(ls >> range >> perms >> offset >> dev >> inode)) continue;
    std::getline(ls, path);
    path = trim(path);
    if (path != exe_path) continue;
    auto dash = range.find('-');
    if (dash == std::string::npos) continue;
    uint64_t start = 0;
    if (!parse_u64("0x" + range.substr(0, dash), start)) continue;
    return start;
  }

  throw std::runtime_error("failed to find exe base in /proc/" + std::to_string(pid) + "/maps for: " + exe_path);
}

} // namespace dgpp
