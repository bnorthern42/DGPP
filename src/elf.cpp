// File: src/elf.cpp
#include "elf.hpp"
#include <elf.h>
#include <fcntl.h>
#include <stdexcept>
#include <sys/mman.h>
#include <sys/stat.h>
#include <unistd.h>
#include <cstring>

namespace dgpp {

static void throw_sys(const std::string& what) {
  throw std::runtime_error(what + ": " + std::string(std::strerror(errno)));
}

ElfFile::ElfFile(const std::string& path) : path_(path) {
  fd_ = ::open(path.c_str(), O_RDONLY);
  if (fd_ < 0) throw_sys("open ELF");

  struct stat st{};
  if (::fstat(fd_, &st) < 0) throw_sys("fstat ELF");
  size_ = (size_t)st.st_size;

  map_ = ::mmap(nullptr, size_, PROT_READ, MAP_PRIVATE, fd_, 0);
  if (map_ == MAP_FAILED) throw_sys("mmap ELF");

  base_ = (const unsigned char*)map_;

  if (size_ < sizeof(Elf64_Ehdr)) throw std::runtime_error("ELF too small");

  auto* eh = (const Elf64_Ehdr*)base_;
  if (std::memcmp(eh->e_ident, ELFMAG, SELFMAG) != 0) throw std::runtime_error("not an ELF file");
  if (eh->e_ident[EI_CLASS] != ELFCLASS64) throw std::runtime_error("not ELF64");
  if (eh->e_ident[EI_DATA] != ELFDATA2LSB) throw std::runtime_error("not little-endian ELF64");
  etype_ = eh->e_type;

  load_symbols();
}

ElfFile::~ElfFile() {
  if (map_ && map_ != MAP_FAILED) ::munmap(map_, size_);
  if (fd_ >= 0) ::close(fd_);
}

uint16_t ElfFile::e_type() const { return etype_; }
bool ElfFile::is_pie() const { return etype_ == ET_DYN; }

static const Elf64_Shdr* shdr_at(const unsigned char* base, const Elf64_Ehdr* eh, size_t i) {
  auto* sh = (const Elf64_Shdr*)(base + eh->e_shoff);
  return &sh[i];
}

bool ElfFile::load_symbols() {
  if (loaded_) return true;

  auto* eh = (const Elf64_Ehdr*)base_;
  if (eh->e_shoff == 0 || eh->e_shnum == 0) {
    loaded_ = true;
    return true;
  }

  // Section header string table
  const Elf64_Shdr* shstr = shdr_at(base_, eh, eh->e_shstrndx);
  const char* shstrtab = (const char*)(base_ + shstr->sh_offset);

  auto load_symtab = [&](const Elf64_Shdr* symsec)->bool {
    if (!symsec || symsec->sh_entsize == 0) return false;
    const Elf64_Shdr* strsec = shdr_at(base_, eh, symsec->sh_link);
    const char* strtab = (const char*)(base_ + strsec->sh_offset);

    size_t n = symsec->sh_size / symsec->sh_entsize;
    auto* syms = (const Elf64_Sym*)(base_ + symsec->sh_offset);

    for (size_t i = 0; i < n; i++) {
      const Elf64_Sym& s = syms[i];
      if (s.st_name == 0) continue;
      std::string nm = std::string(strtab + s.st_name);
      if (nm.empty()) continue;
      SymbolInfo si;
      si.name = nm;
      si.value = (uint64_t)s.st_value;
      si.size = (uint64_t)s.st_size;
      si.type = (uint8_t)ELF64_ST_TYPE(s.st_info);
      // Keep functions + objects; skip section/file symbols
      if (si.type == STT_FUNC || si.type == STT_OBJECT) {
        by_name_[si.name] = symbols_.size();
        symbols_.push_back(si);
      }
    }
    return true;
  };

  const Elf64_Shdr* symtab = nullptr;
  const Elf64_Shdr* dynsym = nullptr;

  for (size_t i = 0; i < eh->e_shnum; i++) {
    const Elf64_Shdr* sh = shdr_at(base_, eh, i);
    const char* name = shstrtab + sh->sh_name;
    if (sh->sh_type == SHT_SYMTAB) symtab = sh;
    if (sh->sh_type == SHT_DYNSYM) dynsym = sh;
    (void)name;
  }

  // Prefer symtab, but also load dynsym for stripped cases.
  if (symtab) load_symtab(symtab);
  if (dynsym) load_symtab(dynsym);

  loaded_ = true;
  return true;
}

bool ElfFile::find_symbol(const std::string& name, SymbolInfo& out) const {
  auto it = by_name_.find(name);
  if (it == by_name_.end()) return false;
  out = symbols_[it->second];
  return true;
}

bool ElfFile::resolve_runtime_addr(const std::string& name, uint64_t load_base, uint64_t& out_runtime) const {
  SymbolInfo si;
  if (!find_symbol(name, si)) return false;
  if (is_pie()) out_runtime = load_base + si.value;
  else out_runtime = si.value;
  return true;
}

bool ElfFile::resolve_symbol_by_addr(uint64_t runtime_addr, uint64_t load_base, std::string& out_name, uint64_t& out_sym_start) const {
  // Convert runtime -> link-time for PIE, then find closest <=
  uint64_t link_addr = runtime_addr;
  if (is_pie()) {
    if (runtime_addr < load_base) return false;
    link_addr = runtime_addr - load_base;
  }
  bool found = false;
  uint64_t best = 0;
  std::string best_name;
  for (const auto& s : symbols_) {
    if (s.value == 0) continue;
    if (s.value <= link_addr && s.value >= best) {
      best = s.value;
      best_name = s.name;
      found = true;
    }
  }
  if (!found) return false;
  out_name = best_name;
  out_sym_start = is_pie() ? (load_base + best) : best;
  return true;
}

} // namespace dgpp
