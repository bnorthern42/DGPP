// File: target/testprog.cpp
#include <cstdint>
#include <iostream>
#include <vector>

static int foo(int x) {
  int y = x * 3;
  y += 7;
  return y;
}

int main(int argc, char** argv) {
  std::vector<int> v{1,2,3,4,5};
  int sum = 0;
  for (int n : v) {
    sum += foo(n);
  }

  std::cout << "sum=" << sum << "\n";

  volatile std::uint64_t sink = (std::uint64_t)sum;
  if (argc > 1) sink += 1;
  return (int)sink;
}
