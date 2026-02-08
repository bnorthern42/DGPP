// File: src/util.hpp
#pragma once
#include <cstdint>
#include <string>
#include <vector>

namespace dgpp {

// string helpers
std::string trim(const std::string& s);
bool starts_with(const std::string& s, const std::string& prefix);

// Split on ASCII whitespace, collapsing runs, trimming ends.
// Example: "x/32xb  $rsp" -> {"x/32xb","$rsp"}
std::vector<std::string> split_ws(const std::string& s);

// parsing helpers
bool parse_u64(const std::string& s, uint64_t& out);
bool parse_i64(const std::string& s, int64_t& out);

// formatting
std::string hex_u64(uint64_t v);

// proc helpers
std::string proc_exe_path(pid_t pid);

// Returns PIE load bias (aka "base") suitable for: runtime = base + st_value.
// Implementation computes base = mapping_start - file_offset for the executable mapping.
uint64_t find_exe_base_from_maps(pid_t pid, const std::string& exe_path);

} // namespace dgpp
