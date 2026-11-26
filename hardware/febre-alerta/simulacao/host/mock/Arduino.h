// Mock mínimo do ambiente Arduino (Seeed nRF52 / Adafruit core) para rodar o
// firmware no PC com sensores simulados. NÃO é usado no hardware real.
#pragma once
#include <cstdint>
#include <cstdio>
#include <cstdarg>
#include <cstring>
#include <cmath>
#include <string>
#include <algorithm>
#include <functional>
#include <deque>
using std::min; using std::max; using std::isnan;

#define HIGH 1
#define LOW 0
#define INPUT 0
#define OUTPUT 1
#define INPUT_PULLUP 2
enum { D0 = 0, D1, D2, D3, D4, D5, D6, D7, D8, D9, D10 };
#define A0 D0
#define A1 D1
#define A2 D2
#define LED_RED 11
#define LED_GREEN 13
#define LED_BLUE 12
#define PIN_VBAT 32
#define VBAT_ENABLE 14
#define PIN_CHARGING_CURRENT 22
#define PIN_LSM6DS3TR_C_POWER 15
enum { AR_DEFAULT, AR_INTERNAL, AR_INTERNAL_3_0, AR_INTERNAL_2_4, AR_INTERNAL_1_8, AR_INTERNAL_1_2, AR_VDD4 };
#define constrain(x, lo, hi) ((x) < (lo) ? (lo) : ((x) > (hi) ? (hi) : (x)))

// ---- estado da simulação (definido em sim.cpp / harness) ----
namespace sim {
  extern uint64_t us;                 // relógio simulado
  extern int pinMode_[64], pinLevel[64];
  extern int aref;
  extern std::function<int(int pin)> analog;     // modelo dos sinais analógicos
  extern std::function<void(float*)> accel;      // modelo do acelerômetro (g)
  extern std::function<int(int pin)> digitalIn;  // botões
  extern bool echo;                              // imprime Serial?
  extern std::deque<std::string> serialIn;
}

inline unsigned long millis() { return (unsigned long)(sim::us / 1000); }
inline unsigned long micros() { return (unsigned long)sim::us; }
inline void delay(unsigned long ms) { sim::us += (uint64_t)ms * 1000; }
inline void delayMicroseconds(unsigned int u) { sim::us += u; }
inline void pinMode(int p, int m) { sim::pinMode_[p] = m; if (m == INPUT_PULLUP) sim::pinLevel[p] = HIGH; }
inline void digitalWrite(int p, int v) { sim::pinLevel[p] = v; }
inline int  digitalRead(int p) { return sim::digitalIn ? sim::digitalIn(p) : sim::pinLevel[p]; }
inline void analogReadResolution(int) {}
inline void analogReference(int r) { sim::aref = r; }
inline void analogOversampling(int) {}
inline int  analogRead(int p) { return sim::analog(p); }

class String {
 public:
  std::string s;
  String() {}
  String(const char* c) : s(c ? c : "") {}
  String(const std::string& c) : s(c) {}
  void trim() { size_t a = s.find_first_not_of(" \t\r\n"), b = s.find_last_not_of(" \t\r\n");
                s = a == std::string::npos ? "" : s.substr(a, b - a + 1); }
  void toUpperCase() { for (auto& ch : s) ch = toupper(ch); }
  bool startsWith(const char* p) const { return s.rfind(p, 0) == 0; }
  String substring(size_t i) const { return i < s.size() ? String(s.substr(i)) : String(); }
  float toFloat() const { return (float)atof(s.c_str()); }
  bool operator==(const char* o) const { return s == o; }
  const char* c_str() const { return s.c_str(); }
};

struct SerialMock {
  void begin(long) {}
  operator bool() const { return true; }
  int printf(const char* f, ...) { if (!sim::echo) return 0; va_list a; va_start(a, f); int r = vprintf(f, a); va_end(a); return r; }
  void println(const char* t) { if (sim::echo) puts(t); }
  int available() { return !sim::serialIn.empty(); }
  String readStringUntil(char) { std::string t = sim::serialIn.front(); sim::serialIn.pop_front(); return String(t); }
};
extern SerialMock Serial;
