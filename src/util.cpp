// File: src/util.cpp
#include "util.hpp"

#include <algorithm>
#include <cctype>
#include <cerrno>
#include <climits>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <fstream>
#include <sstream>
#include <stdexcept>

#include <unistd.h>

namespace dgpp {

static inline bool is_space(unsigned char c) { return std::isspace(c) != 0; }

std::string trim(const std::string& s) {
  size_t b = 0, e = s.size();
  while (b < e && is_space((unsigned char)s[b])) b++;
  while (e > b && is_space((unsigned char)s[e - 1])) e--;
  return s.substr(b, e - b);
}

bool starts_with(const std::string& s, const std::string& prefix) {
  return s.size() >= prefix.size() && std::equal(prefix.begin(), prefix.end(), s.begin());
}

std::vector<std::string> split_ws(const std::string& s) {
  std::vector<std::string> out;
  const size_t n = s.size();
  size_t i = 0;

  while (i < n) {
    while (i < n && is_space((unsigned char)s[i])) i++;
    if (i >= n) break;
    size_t j = i;
    while (j < n && !is_space((unsigned char)s[j])) j++;
    out.emplace_back(s.substr(i, j - i));
    i = j;
  }
  return out;
}

static bool parse_u64_base(const std::string& s, uint64_t& out, int base) {
  errno = 0;
  char* end = nullptr;
  unsigned long long v = std::strtoull(s.c_str(), &end, base);
  if (errno != 0) return false;
  if (end == s.c_str()) return false;
  while (*end && is_space((unsigned char)*end)) ++end;
  if (*end != '\0') return false;
  out = (uint64_t)v;
  return true;
}

bool parse_u64(const std::string& s, uint64_t& out) {
  std::string t = trim(s);
  if (t.empty()) return false;
  // Accept 0x... or decimal.
  if (starts_with(t, "0x") || starts_with(t, "0X")) return parse_u64_base(t, out, 16);
  return parse_u64_base(t, out, 10);
}

bool parse_i64(const std::string& s, int64_t& out) {
  std::string t = trim(s);
  if (t.empty()) return false;

  errno = 0;
  char* end = nullptr;
  long long v = std::strtoll(t.c_str(), &end, 10);
  if (errno != 0) return false;
  if (end == t.c_str()) return false;
  while (*end && is_space((unsigned char)*end)) ++end;
  if (*end != '\0') return false;

  out = (int64_t)v;
  return true;
}

std::string hex_u64(uint64_t v) {
  std::ostringstream oss;
  oss << "0x" << std::hex << std::nouppercase << v;
  return oss.str();
}

std::string proc_exe_path(pid_t pid) {
  std::string link = "/proc/" + std::to_string(pid) + "/exe";
  std::vector<char> buf(4096);
  ssize_t n = ::readlink(link.c_str(), buf.data(), (int)buf.size() - 1);
  if (n < 0) {
    throw std::runtime_error("readlink(" + link + ") failed: " + std::string(std::strerror(errno)));
  }
  buf[(size_t)n] = '\0';
  return std::string(buf.data());
}

struct MapLine {
  uint64_t start = 0;
  uint64_t end = 0;
  std::string perms;
  uint64_t offset = 0;
  std::string path;
};

static bool parse_maps_line(const std::string& line, MapLine& out) {
  // Example:
  // 55f29deb1000-55f29deb3000 r--p 00000000 08:01 12345 /path/to/exe
  // 55f29deb3000-55f29debc000 r-xp 00001000 08:01 12345 /path/to/exe
  std::istringstream iss(line);
  std::string addr, perms, offset, dev, inode;
  if (!(iss >> addr >> perms >> offset >> dev >> inode)) return false;

  auto dash = addr.find('-');
  if (dash == std::string::npos) return false;
  std::string a0 = addr.substr(0, dash);
  std::string a1 = addr.substr(dash + 1);

  uint64_t start = 0, end = 0, off = 0;
  if (!parse_u64_base(a0, start, 16)) return false;
  if (!parse_u64_base(a1, end, 16)) return false;
  if (!parse_u64_base(offset, off, 16)) return false;

  std::string rest;
  std::getline(iss, rest);
  rest = trim(rest); // may be empty

  out.start = start;
  out.end = end;
  out.perms = perms;
  out.offset = off;
  out.path = rest;
  return true;
}

uint64_t find_exe_base_from_maps(pid_t pid, const std::string& exe_path) {
  std::string maps_path = "/proc/" + std::to_string(pid) + "/maps";
  std::ifstream ifs(maps_path);
  if (!ifs) {
    throw std::runtime_error("failed to open " + maps_path);
  }

  // Strategy:
  // Prefer the mapping for exe_path with file offset 0 (r--p typically).
  // Fallback: first mapping for exe_path and compute base = start - offset.
  bool have_fallback = false;
  uint64_t fallback_base = 0;

  std::string line;
  while (std::getline(ifs, line)) {
    MapLine m;
    if (!parse_maps_line(line, m)) continue;
    if (m.path.empty()) continue;

    // maps path can include " (deleted)" suffix; strip it for matching.
    std::string p = m.path;
    const std::string deleted = " (deleted)";
    if (p.size() > deleted.size() && p.compare(p.size() - deleted.size(), deleted.size(), deleted) == 0) {
      p = p.substr(0, p.size() - deleted.size());
      p = trim(p);
    }

    if (p != exe_path) continue;

    // Correct load bias is start - file_offset.
    uint64_t base = m.start - m.offset;

    if (m.offset == 0) {
      return base;
    }

    if (!have_fallback) {
      have_fallback = true;
      fallback_base = base;
    }
  }

  if (have_fallback) return fallback_base;

  throw std::runtime_error("failed to find executable mapping for: " + exe_path);
}

} // namespace dgpp
