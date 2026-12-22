// 極簡 Arduino 模擬層：只為了在電腦上跑 Grafcet 邏輯（不是真的 Arduino）
#pragma once
#include <string>
#include <unistd.h>  // ESP32 的 Arduino.h 也會帶進 link()、read() 等系統函式
#include <cstdio>
#include <cstdarg>
#include <cstring>
#include <cstdint>
#include <cstdlib>
#include <cmath>
#include <deque>
#include <algorithm>

struct String {
  std::string s;
  String() {}
  String(const char *c) : s(c) {}
  String(const std::string &x) : s(x) {}
  explicit String(int v) : s(std::to_string(v)) {}
  String &operator+=(char c) { s += c; return *this; }
  String &operator+=(const char *c) { s += c; return *this; }
  String &operator+=(const String &o) { s += o.s; return *this; }
  String &operator+=(int v) { s += std::to_string(v); return *this; }
  String operator+(const String &o) const { return String(s + o.s); }
  String operator+(const char *o) const { return String(s + o); }
  void trim() {
    size_t a = s.find_first_not_of(" \t\r\n"), b = s.find_last_not_of(" \t\r\n");
    s = (a == std::string::npos) ? "" : s.substr(a, b - a + 1);
  }
  void toUpperCase() { for (auto &c : s) c = toupper(c); }
  unsigned length() const { return s.size(); }
  char operator[](int i) const { return s[i]; }
  const char *c_str() const { return s.c_str(); }
  bool operator==(const char *c) const { return s == c; }
  bool operator==(const String &o) const { return s == o.s; }
  bool operator!=(const char *c) const { return s != c; }
  bool startsWith(const char *p) const { return s.rfind(p, 0) == 0; }
  String substring(int a) const { return String(s.substr(a)); }
  String substring(int a, int b) const { return String(s.substr(a, b - a)); }
  int indexOf(char c, int from = 0) const { auto p = s.find(c, from); return p == std::string::npos ? -1 : (int)p; }
  long toInt() const { return atol(s.c_str()); }
};
inline String operator+(const char *a, const String &b) { return String(std::string(a) + b.s); }

// 模擬時鐘（毫秒）
extern unsigned long simNowMs;
inline unsigned long millis() { return simNowMs; }
inline unsigned long micros() { return simNowMs * 1000UL; }
inline void delay(unsigned long ms) { simNowMs += ms; }

// 序列埠：in = 別人送來的；out = 這個模組送出去的（一行一筆）
struct Stream {
  std::deque<char> in;
  std::deque<std::string> out;
  std::string name;
  std::string partial;
  bool echo = true;
  int available() { return (int)in.size(); }
  int read() { char c = in.front(); in.pop_front(); return c; }
  void emit(const std::string &line) {
    if (echo) ::printf("%7.2fs [%s] %s\n", simNowMs / 1000.0, name.c_str(), line.c_str());
    out.push_back(line);
  }
  void println(const String &x) { emit(x.s); }
  void println(const char *x) { emit(x); }
  void printf(const char *f, ...) {
    char buf[256]; va_list a; va_start(a, f); vsnprintf(buf, sizeof buf, f, a); va_end(a);
    std::string t = buf; if (!t.empty() && t.back() == '\n') t.pop_back(); emit(t);
  }
  void begin(unsigned long, int = 0, int = -1, int = -1) {}
  void feed(const std::string &c) { for (char ch : c) in.push_back(ch); }
  bool pop(std::string &line) { if (out.empty()) return false; line = out.front(); out.pop_front(); return true; }
};
extern Stream Serial;

template <class T, class L, class H> T constrain(T x, L lo, H hi) { return x < lo ? lo : (x > hi ? hi : x); }
inline void pinMode(int, int) {}
inline void digitalWrite(int, int) {}
inline void tone(int, int, int = 0) {}
#define SERIAL_8N1 0
#define HIGH 1
#define LOW 0
#define OUTPUT 1
#define INPUT 0
#define INPUT_PULLUP 2
