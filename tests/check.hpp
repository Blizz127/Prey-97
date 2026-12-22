// Minimal checks that stay active in release builds, unlike assert().
#pragma once
#include <cmath>
#include <iostream>
#include <stdexcept>
#include <string>

inline int failures = 0;
#define CHECK(cond) \
  do { if (!(cond)) { ++failures; std::cerr << __FILE__ << ":" << __LINE__ << ": " #cond "\n"; } } while (0)
#define CHECK_NEAR(a, b, eps) \
  do { double a_ = (a), b_ = (b); if (!(std::abs(a_ - b_) <= (eps))) { ++failures; \
    std::cerr << __FILE__ << ":" << __LINE__ << ": " #a " = " << a_ << ", expected " << b_ << "\n"; } } while (0)
template <class F>
void checkThrows(F f, const std::string& expected, int line) {
  try { f(); } catch (const std::exception& e) {
    if (std::string(e.what()).find(expected) != std::string::npos) return;
    ++failures; std::cerr << "line " << line << ": wrong error: " << e.what() << "\n"; return;
  }
  ++failures; std::cerr << "line " << line << ": expected error containing: " << expected << "\n";
}
#define CHECK_THROWS(expr, text) checkThrows([&] { expr; }, text, __LINE__)
inline int finish(const char* name) {
  std::cout << name << ": " << (failures ? "FAIL" : "PASS") << "\n";
  return failures ? 1 : 0;
}
