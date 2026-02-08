# File: CMakeLists.txt
cmake_minimum_required(VERSION 3.16)
project(DGPP LANGUAGES CXX)

set(CMAKE_CXX_STANDARD 17)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_CXX_EXTENSIONS OFF)

option(DGPP_BUILD_TARGET "Build the sample target program" ON)

add_executable(dgpp
  src/main.cpp
  src/util.cpp
  src/ptrace.cpp
  src/breakpoint.cpp
  src/elf.cpp
  src/dwarf.cpp
  src/expr.cpp
  src/commands.cpp
  src/debugger.cpp
  src/json.cpp
)
target_sources(dgpp PRIVATE src/line_edit.cpp)

target_include_directories(dgpp PRIVATE src)

# libdwarf is used for DWARF line resolution.
find_package(PkgConfig REQUIRED)
pkg_check_modules(LIBDWARF QUIET libdwarf)

if (LIBDWARF_FOUND)
  target_include_directories(dgpp PRIVATE ${LIBDWARF_INCLUDE_DIRS})
  target_link_libraries(dgpp PRIVATE ${LIBDWARF_LIBRARIES})
  target_compile_definitions(dgpp PRIVATE DGPP_HAVE_LIBDWARF=1)
else()
  message(WARNING "libdwarf not found. DWARF file:line breakpoints/backtrace lines will be limited. Install libdwarf-dev (or equivalent).")
  target_compile_definitions(dgpp PRIVATE DGPP_HAVE_LIBDWARF=0)
endif()

if (DGPP_BUILD_TARGET)
  add_subdirectory(target)
endif()
