# File: target/CMakeLists.txt
cmake_minimum_required(VERSION 3.16)

add_executable(testprog testprog.cpp)
target_compile_options(testprog PRIVATE -g -O0 -fno-omit-frame-pointer)
