// File: src/line_edit.cpp
#include "line_edit.hpp"

#include <cerrno>
#include <cstdio>
#include <cstring>
#include <termios.h>
#include <unistd.h>

namespace dgpp {

static bool write_all(const char* s, size_t n) {
  while (n) {
    ssize_t w = ::write(STDOUT_FILENO, s, n);
    if (w < 0) {
      if (errno == EINTR) continue;
      return false;
    }
    s += (size_t)w;
    n -= (size_t)w;
  }
  return true;
}

static bool write_str(const std::string& s) {
  return write_all(s.data(), s.size());
}

static bool set_raw_mode(termios& oldt) {
  if (tcgetattr(STDIN_FILENO, &oldt) != 0) return false;
  termios raw = oldt;

  // "raw-ish" mode: disable canonical, echo; keep signals
  raw.c_lflag &= (tcflag_t)~(ECHO | ICANON | IEXTEN);
  raw.c_iflag &= (tcflag_t)~(IXON | ICRNL | INPCK | ISTRIP);
  raw.c_oflag &= (tcflag_t)~(OPOST);
  raw.c_cflag |= (CS8);

  raw.c_cc[VMIN]  = 1;
  raw.c_cc[VTIME] = 0;

  if (tcsetattr(STDIN_FILENO, TCSAFLUSH, &raw) != 0) return false;
  return true;
}

static void restore_mode(const termios& oldt) {
  (void)tcsetattr(STDIN_FILENO, TCSAFLUSH, &oldt);
}

static bool read_byte(char& out) {
  for (;;) {
    ssize_t r = ::read(STDIN_FILENO, &out, 1);
    if (r == 1) return true;
    if (r < 0 && errno == EINTR) continue;
    return false;
  }
}

static void redraw_line(const std::string& prompt, const std::string& buf, size_t cursor) {
  // CR + clear whole line + print prompt+buf, then move cursor back if needed.
  // \x1b[2K = clear entire line
  // \r      = carriage return
  std::string out;
  out += "\r\x1b[2K";
  out += prompt;
  out += buf;

  // Move cursor to (prompt.size + cursor)
  // We printed prompt+buf, cursor currently at end; move left by (buf.size - cursor)
  size_t tail = buf.size() - cursor;
  if (tail > 0) {
    out += "\x1b[";
    out += std::to_string(tail);
    out += "D";
  }
  (void)write_str(out);
}

static bool is_printable(char c) {
  unsigned char uc = (unsigned char)c;
  return uc >= 0x20 && uc <= 0x7e;
}

bool read_line_with_history(
  const std::string& prompt,
  std::string& out_line,
  std::vector<std::string>& history
) {
  out_line.clear();

  termios oldt{};
  if (!set_raw_mode(oldt)) {
    // Fallback: normal getline behavior if raw mode fails.
    restore_mode(oldt);
    if (!write_str(prompt)) return false;
    std::string line;
    if (!std::getline(std::cin, line)) return false;
    out_line = line;
    if (!out_line.empty()) history.push_back(out_line);
    return true;
  }

  // Print prompt
  (void)write_str(prompt);

  std::string buf;
  size_t cursor = 0;

  // History navigation state
  // hist_pos == history.size() means "editing a new line"
  size_t hist_pos = history.size();
  std::string scratch; // stores the in-progress line when user goes into history

  auto accept = [&]() {
    (void)write_str("\n");
    out_line = buf;
    restore_mode(oldt);

    // store non-empty commands
    if (!out_line.empty()) history.push_back(out_line);
    return true;
  };

  for (;;) {
    char c = 0;
    if (!read_byte(c)) {
      restore_mode(oldt);
      return false;
    }

    // Enter
    if (c == '\r' || c == '\n') {
      return accept();
    }

    // Ctrl-D: EOF if line empty; otherwise delete at cursor (like many shells)
    if (c == 0x04) {
      if (buf.empty()) {
        (void)write_str("\n");
        restore_mode(oldt);
        return false;
      }
      if (cursor < buf.size()) {
        buf.erase(cursor, 1);
        redraw_line(prompt, buf, cursor);
      }
      continue;
    }

    // Backspace
    if (c == 0x7f || c == 0x08) {
      if (cursor > 0) {
        buf.erase(cursor - 1, 1);
        cursor--;
        redraw_line(prompt, buf, cursor);
      }
      continue;
    }

    // Ctrl-A: home
    if (c == 0x01) {
      cursor = 0;
      redraw_line(prompt, buf, cursor);
      continue;
    }

    // Ctrl-E: end
    if (c == 0x05) {
      cursor = buf.size();
      redraw_line(prompt, buf, cursor);
      continue;
    }

    // Ctrl-U: kill to start
    if (c == 0x15) {
      if (cursor > 0) {
        buf.erase(0, cursor);
        cursor = 0;
        redraw_line(prompt, buf, cursor);
      }
      continue;
    }

    // Ctrl-K: kill to end
    if (c == 0x0b) {
      if (cursor < buf.size()) {
        buf.erase(cursor);
        redraw_line(prompt, buf, cursor);
      }
      continue;
    }

    // Escape sequences: arrows, delete, etc.
    if (c == 0x1b) {
      // Read next two bytes at least: ESC [ X
      char c1 = 0, c2 = 0;
      if (!read_byte(c1)) { restore_mode(oldt); return false; }
      if (!read_byte(c2)) { restore_mode(oldt); return false; }

      if (c1 == '[') {
        // Arrow keys:
        // A = up, B = down, C = right, D = left
        if (c2 == 'A') { // Up
          if (!history.empty() && hist_pos > 0) {
            if (hist_pos == history.size()) scratch = buf;
            hist_pos--;
            buf = history[hist_pos];
            cursor = buf.size();
            redraw_line(prompt, buf, cursor);
          }
          continue;
        }
        if (c2 == 'B') { // Down
          if (hist_pos < history.size()) {
            hist_pos++;
            if (hist_pos == history.size()) buf = scratch;
            else buf = history[hist_pos];
            cursor = buf.size();
            redraw_line(prompt, buf, cursor);
          }
          continue;
        }
        if (c2 == 'C') { // Right
          if (cursor < buf.size()) {
            cursor++;
            redraw_line(prompt, buf, cursor);
          }
          continue;
        }
        if (c2 == 'D') { // Left
          if (cursor > 0) {
            cursor--;
            redraw_line(prompt, buf, cursor);
          }
          continue;
        }

        // Delete often comes as ESC [ 3 ~
        if (c2 == '3') {
          char c3 = 0;
          if (!read_byte(c3)) { restore_mode(oldt); return false; }
          if (c3 == '~') {
            if (cursor < buf.size()) {
              buf.erase(cursor, 1);
              redraw_line(prompt, buf, cursor);
            }
          }
          continue;
        }
      }

      // Unknown escape; ignore.
      continue;
    }

    // Printable char insert
    if (is_printable(c)) {
      if (hist_pos != history.size()) {
        // If user was viewing history, switch back to "new" editing state but keep current buf.
        hist_pos = history.size();
      }

      buf.insert(buf.begin() + (std::string::difference_type)cursor, c);
      cursor++;
      redraw_line(prompt, buf, cursor);
      continue;
    }

    // Ignore everything else.
  }
}

} // namespace dgpp
