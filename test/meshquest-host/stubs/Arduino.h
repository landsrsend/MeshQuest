#pragma once
#include <cstdint>
#include <cstdio>
#include <cstring>
#include <cstdlib>
#include <cmath>
#ifndef M_PI
#define M_PI 3.14159265358979323846
#endif
extern uint32_t g_millis;
inline uint32_t millis() { return g_millis; }
#include <string>
#include <deque>
struct MockSerial {
  bool connected = true; std::string out; std::deque<uint8_t> in;
  int available() { return (int)in.size(); }
  int read() { if (in.empty()) return -1; int c = in.front(); in.pop_front(); return c; }
  size_t write(const uint8_t* b, size_t n) { out.append((const char*)b, n); return n; }
  operator bool() const { return connected; }
};
extern MockSerial Serial;
