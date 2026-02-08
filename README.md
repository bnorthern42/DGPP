# The I hate AI writing my own code but wanna test models for fun

## See Prompt.md for info on AI used, otherwise...

# DGPP — a minimal Linux x86_64 ptrace debugger (C++17)

DGPP is a practical, open-source “alternative to GDB” focused on:
* Linux x86_64 only
* ptrace-based local debugging
* software breakpoints (INT3)
* ELF symbol resolution
* DWARF file:line breakpoints and source mapping (via libdwarf)
* minimal expression evaluation
* script mode
* stable JSON output mode

## Non-goals
* No remote debugging protocol
* No kernel modules
* No GUI
* No full C/C++ expression evaluator
* No cross-architecture support
* No Windows/macOS support

## Dependencies
* C++17 compiler: `g++` or `clang++`
* CMake 3.16+
* Optional but recommended: `libdwarf` development package (for DWARF file:line)

On Debian/Ubuntu:
* `sudo apt-get install cmake g++ pkg-config libdwarf-dev`

On Fedora:
* `sudo dnf install cmake gcc-c++ pkgconf-pkg-config libdwarf-devel`

## Build
```bash
git clone <this-repo> dgpp
cd dgpp
cmake -S . -B build -DCMAKE_BUILD_TYPE=Release
cmake --build build -j
```

This builds:
* `build/dgpp`
* `build/target/testprog` (sample target)

## Build + Run Instructions

### Build DGPP + Sample Target
```bash
cmake -S . -B build -DCMAKE_BUILD_TYPE=Release
cmake --build build -j
```

### Run DGPP and Auto-Launch Target
```bash
./build/dgpp -- ./build/target/testprog
```

### Run the Smoke Test Script
```bash
./build/dgpp --script scripts/smoke.dgpp -- ./build/target/testprog
```

### JSON Mode
```bash
./build/dgpp --json -- ./build/target/testprog
```

### Attach to an Existing PID
```bash
./build/dgpp
```
Then in the prompt:
```
(dgpp) attach 12345
(dgpp) break main
(dgpp) continue
```

### If Attach Fails (Yama)
Check:
```bash
cat /proc/sys/kernel/yama/ptrace_scope
```
Temporary fix (until reboot):
```bash
echo 0 | sudo tee /proc/sys/kernel/yama/ptrace_scope
```
Or run DGPP as root.

## Example Sessions

### Plain Text CLI Transcript (Typical)
```
$ ./build/dgpp -- ./build/target/testprog
Launched PID 12340: /home/user/DGPP/build/target/testprog (base 0x55b4f5c0d000, PIE true)
Stopped: launch_stop

(dgpp) break main
Breakpoint at 0x55b4f5c0e1a0 (enabled, spec: main, temporary: false)

(dgpp) continue
Continued
Hit breakpoint at 0x55b4f5c0e1a0
Reason: breakpoint, signal: 5, RIP: 0x55b4f5c0e1a0
Location: main at .../target/testprog.cpp:12

(dgpp) bt
#0 0x55b4f5c0e1a0 main at .../target/testprog.cpp:12
#1 0x7f3a2c1a2d90 __libc_start_main
#2 0x55b4f5c0e0d5 _start

(dgpp) regs
rip=0x55b4f5c0e1a0 rax=0x0 rbx=0x0 rcx=0x0 rdx=0x0 rsi=0x0 rdi=0x0 rbp=0x7ffd12345000 rsp=0x7ffd12344fb0 r8=0x0 r9=0x0 r10=0x0 r11=0x0 r12=0x0 r13=0x0 r14=0x0 r15=0x0 rflags=0x202

(dgpp) x/32xb $rsp
0x7ffd12344fb0 (32 units):
  90 2d 1a 2c 3a 7f 00 00 00 00 00 00 00 00 00 00
  01 00 00 00 00 00 00 00 b0 4f 34 12 fd 7f 00 00

(dgpp) step
Stepped
Stopped: trap, signal: 5, RIP: 0x55b4f5c0e1a7
Location: main at .../target/testprog.cpp:13

(dgpp) continue
Continued
Exited with code 52

(dgpp) quit
Quit
```

### JSON Mode Transcript (Parseable Integration)
In JSON mode, inputs (e.g., "break main", "continue") are sent via stdin or interactive prompt, and all outputs are in JSON format. Here's an example with implied commands:

```
$ ./build/dgpp --json -- ./build/target/testprog
{"ok":true,"cmd":"launch","result":{"base":"0x55b4f5c0d000","event":"stopped","exe":"/home/user/DGPP/build/target/testprog","pid":12340,"pie":true,"reason":"launch_stop"},"error":null}
{"ok":true,"cmd":"break","result":{"addr":"0x55b4f5c0e1a0","enabled":true,"spec":"main","temporary":false},"error":null}
{"ok":true,"cmd":"continue","result":{"bp_addr":"0x55b4f5c0e1a0","event":"stopped","location":{"file":".../target/testprog.cpp","function":"main","line":12},"pid":12340,"reason":"breakpoint","rip":"0x55b4f5c0e1a0","signal":5},"error":null}
{"ok":true,"cmd":"regs","result":{"regs":{"rax":"0x0","rbp":"0x7ffd12345000","rbx":"0x0","rcx":"0x0","rdi":"0x0","rdx":"0x0","rflags":"0x202","rip":"0x55b4f5c0e1a0","rsi":"0x0","rsp":"0x7ffd12344fb0","r10":"0x0","r11":"0x0","r12":"0x0","r13":"0x0","r14":"0x0","r15":"0x0","r8":"0x0","r9":"0x0"}},"error":null}
{"ok":true,"cmd":"x","result":{"addr":"0x7ffd12344fb0","count":32,"data_hex":["90","2d","1a","2c","3a","7f","00","00","00","00","00","00","00","00","00","00","01","00","00","00","00","00","00","00","b0","4f","34","12","fd","7f","00","00"],"unit":"byte"},"error":null}
{"ok":true,"cmd":"continue","result":{"event":"exited","exit_code":52,"pid":12340},"error":null}
{"ok":true,"cmd":"quit","result":{"event":"quit"},"error":null}
```

## Script Mode Example
Here's the content of the sample script `scripts/smoke.dgpp` for reference:

```
# DGPP smoke test script
help
break main
continue
bt
regs
x/32xb $rsp
step
eval $rip
continue
quit
```

## Sample Target CMakeLists.txt
For reference, the `target/CMakeLists.txt` for building the sample program:

```
add_executable(testprog testprog.cpp)
target_compile_options(testprog PRIVATE -g -O0 -fno-omit-frame-pointer)
# Use PIE by default on many distros; that's fine. Ensure debug symbols remain.
```

## Attaching to a PID
As shown in the run instructions above.

## Ptrace Permissions (Yama)
If attach fails with EPERM, check:
```
/proc/sys/kernel/yama/ptrace_scope
```
Temporary (until reboot):
```
echo 0 | sudo tee /proc/sys/kernel/yama/ptrace_scope
```
Or run DGPP as root.

## Notes on PIE/ASLR
DGPP resolves the executable base address from `/proc/<pid>/maps` and computes runtime addresses for symbols and DWARF line entries accordingly.

## License
MIT (see source headers for intent; you can add a LICENSE file if desired).