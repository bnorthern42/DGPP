// File: src/util.hpp
#pragma once
#include <cstdint>
#include <string>
#include <vector>

namespace dgpp {

std::string hex_u64(uint64_t v);
std::string trim(const std::string& s);

std::vector<std::string> split_ws(const std::string& s);

bool starts_with(const std::string& s, const std::string& p);

bool parse_u64(const std::string& s, uint64_t& out); // hex (0x) or dec
bool parse_i64(const std::string& s, int64_t& out);

std::string read_file_all(const std::string& path);
bool file_exists(const std::string& path);

std::string proc_exe_path(pid_t pid);
std::string proc_maps(pid_t pid);

uint64_t find_exe_base_from_maps(pid_t pid, const std::string& exe_path);
uint64_t align_down(uint64_t v, uint64_t a);

std::string path_basename(const std::string& p);

} // namespace dgpp
