// File: src/elf.hpp
#pragma once
#include <cstdint>
#include <string>
#include <unordered_map>
#include <vector>

namespace dgpp {

struct SymbolInfo {
  std::string name;
  uint64_t value = 0;   // st_value
  uint64_t size = 0;
  uint8_t type = 0;
};

class ElfFile {
public:
  explicit ElfFile(const std::string& path);
  ~ElfFile();

  bool is_pie() const; // ET_DYN
  uint16_t e_type() const;

  // Resolve symbol name -> st_value (link-time)
  bool find_symbol(const std::string& name, SymbolInfo& out) const;

  // Resolve runtime address given a load base (PIE uses base, ET_EXEC base is ignored)
  bool resolve_runtime_addr(const std::string& name, uint64_t load_base, uint64_t& out_runtime) const;

  // Best-effort: resolve runtime address -> symbol name (closest <= addr)
  bool resolve_symbol_by_addr(uint64_t runtime_addr, uint64_t load_base, std::string& out_name, uint64_t& out_sym_start) const;

private:
  std::string path_;
  int fd_ = -1;
  void* map_ = nullptr;
  size_t size_ = 0;

  const unsigned char* base_ = nullptr;

  bool load_symbols();

  bool loaded_ = false;
  uint16_t etype_ = 0;

  std::vector<SymbolInfo> symbols_;
  std::unordered_map<std::string, size_t> by_name_;
};

} // namespace dgpp
