# Prompt used for generation.
# Model: ChatGPT 5.2 Thinking
# Bugs Still exist like around command line arg parsing
# Not fully tested
```txt
You are a senior systems engineer and toolchain developer. Your job is to design and implement a practical, working, open-source “alternative to GDB” debugger for Linux x86_64, written primarily in modern C++ (C++17), with minimal dependencies.

GOAL
Build a command-line debugger named “DGPP” that can:
- launch a target program OR attach to an existing PID
- set/clear/list breakpoints by symbol name and by file:line (DWARF)
- continue / interrupt / single-step / step-over / step-out
- read/write memory (hex dump + write bytes)
- read/write registers
- show a backtrace with function names + source lines when available
- evaluate very small expressions for integer arithmetic and register/memory deref (basic only)
- provide a “script mode” that can run a list of commands from a file
- provide a stable, parseable JSON output mode for integrations

NON-GOALS (be explicit)
- No full remote debugging protocol
- No kernel modules
- No GUI
- No full C/C++ expression evaluator like GDB (only a small subset)
- No cross-architecture support (only Linux x86_64)
- No Windows/macOS support

HARD CONSTRAINTS
- Must be a real implementation using ptrace (or equivalent Linux facilities) plus DWARF parsing.
- Prefer no heavy frameworks. Acceptable: libelf + libdwarf OR a small single-header DWARF reader if you implement it.
- Must compile with clang++ or g++ on a typical Linux distro.
- Must include a build system (CMake).
- Must include a minimal test target program and a smoke-test script demonstrating key features.
- Must include a README with usage examples.

DELIVERABLE FORMAT (VERY IMPORTANT)
Output in this exact order:
1) High-level architecture (components, responsibilities, data flow)
2) Detailed design: data structures + state machines for debug loop
3) Command language spec (EBNF-like) + JSON output schema
4) Security and safety notes (ptrace permission, Yama, capabilities, failure modes)
5) Step-by-step implementation plan (milestones)
6) Full source code as a multi-file repository tree.
   - Use code fences with file paths like:
     ```cpp
     // File: src/main.cpp
     ...
     ```
   - Include ALL files needed to build and run.
7) Build + run instructions
8) Example sessions: plain text CLI transcript + JSON mode transcript

ENGINEERING REQUIREMENTS
- Robust error handling: every syscall checked, clear error messages.
- Support PIE binaries and ASLR: resolve runtime addresses correctly.
- Symbol resolution:
  - Use ELF symbols for function names when present.
  - Use DWARF line tables for file:line breakpoints.
- Breakpoints:
  - Software breakpoints using INT3 (0xCC)
  - Correctly handle restoring original byte, instruction pointer adjustments, and re-inserting breakpoint after single-step.
- Stepping:
  - Step-in: single instruction step.
  - Step-over: set temporary breakpoint at next instruction (or next line) and continue.
  - Step-out: run until return address (use frame unwind/backtrace to find caller).
- Backtrace:
  - Implement frame-pointer based stack walking when possible; fall back to DWARF CFI if you can.
  - At minimum, produce something useful with symbols.
- Expression evaluator (basic):
  - integers, + - * / %, parentheses
  - registers like $rip, $rax, etc.
  - memory deref like *(0x7ffd...) and *($rsp + 8)
  - no C++ types, no structs
- JSON mode:
  - Every command can optionally emit a JSON object with fields: { "ok": bool, "cmd": string, "result": ..., "error": ... }

QUALITY BAR
- Code should be clean, modular, and readable.
- Prefer small classes with clear interfaces.
- Include comments where needed, but not excessive.
- Include at least one target program with debug symbols and a walkthrough that demonstrates:
  - break main
  - run
  - bt
  - regs
  - x/32xb $rsp
  - step
  - continue
  - quit

ASSUMPTIONS
- The user will compile targets with -g and without stripping.
- Linux with ptrace enabled.
- If needed, instruct the user to adjust /proc/sys/kernel/yama/ptrace_scope or run with sudo.

NOW PRODUCE THE COMPLETE OUTPUT. DO NOT ASK ME QUESTIONS. DO NOT OMIT FILES. DO NOT SUMMARIZE IN PLACE OF CODE.
```