// File: src/line_edit.hpp
#pragma once
#include <string>
#include <vector>
#include <iostream>

namespace dgpp {

// Reads one line from stdin with basic editing + history.
// - Up/Down: history navigation
// - Left/Right: cursor movement
// - Backspace/Delete: delete char
// - Ctrl-A/Ctrl-E: home/end
// - Ctrl-U: kill to start of line
// - Ctrl-K: kill to end of line
// - Enter: accept line
// - Ctrl-D on empty line: returns false (EOF)
// Returns true if a line was read; false if EOF/quit-input.
bool read_line_with_history(
  const std::string& prompt,
  std::string& out_line,
  std::vector<std::string>& history
);

} // namespace dgpp
