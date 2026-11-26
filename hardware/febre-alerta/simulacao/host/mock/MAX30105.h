#pragma once
// Mock da SparkFun MAX3010x: gera amostras a 50/s a partir de sim::ppg enquanto ligado.
#include "Arduino.h"
#include "Wire.h"
#define I2C_SPEED_FAST 400000
namespace sim { extern std::function<void(double t, uint32_t& ir, uint32_t& red)> ppg; extern double ppgOnSeg; }
class MAX30105 {
 public:
  bool begin(TwoWire&, uint32_t) { return true; }
  void setup(uint8_t, uint8_t, uint8_t, int, int, int) {}
  void shutDown() { on = false; }
  void wakeUp() { on = true; prox = sim::us; fifo.clear(); }
  uint16_t check() {
    if (!on) return 0;
    while (prox + 20000 <= sim::us) {
      prox += 20000; uint32_t ir, red; sim::ppg(prox / 1e6, ir, red);
      fifo.push_back({ir, red}); if (fifo.size() > 32) fifo.pop_front();   // FIFO de 32
      sim::ppgOnSeg += 0.02;
    }
    return (uint16_t)fifo.size();
  }
  bool available() { return !fifo.empty(); }
  uint32_t getFIFOIR() { return fifo.front().first; }
  uint32_t getFIFORed() { return fifo.front().second; }
  void nextSample() { fifo.pop_front(); }
 private:
  bool on = false; uint64_t prox = 0;
  std::deque<std::pair<uint32_t, uint32_t>> fifo;
};
