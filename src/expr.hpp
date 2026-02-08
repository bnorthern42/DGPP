// File: src/expr.hpp
#pragma once
#include <cstdint>
#include <string>
#include <sys/user.h>

namespace dgpp {

class ExprEval {
public:
  // Evaluate expression to uint64.
  // regs are used for $rax, $rip, etc. memread callback used for *(expr).
  using MemReadFn = uint64_t(*)(void* user, uint64_t addr);

  static bool eval_u64(const std::string& expr,
                       const user_regs_struct& regs,
                       MemReadFn memread,
                       void* mem_user,
                       uint64_t& out,
                       std::string& err);

private:
  // internal
};

bool reg_lookup(const user_regs_struct& regs, const std::string& name, uint64_t& out);

} // namespace dgpp
