// File: src/result.hpp
#pragma once
#include <string>
#include "json.hpp"

namespace dgpp {

struct CommandResult {
  bool ok = false;
  std::string cmd;      // normalized command name (e.g. "break", "continue", "regs")
  JsonValue result = jnull();
  std::string error;    // non-empty when ok==false
};

} // namespace dgpp
