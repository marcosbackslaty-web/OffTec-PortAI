#pragma once
#include "Arduino.h"
#define I2C_MODE 0
struct SensorSettings { uint8_t gyroEnabled = 1; uint16_t gyroRange = 2000; uint16_t gyroSampleRate = 416;
  uint16_t gyroBandWidth = 400; uint8_t accelEnabled = 1; uint8_t accelODROff = 1; uint16_t accelRange = 16;
  uint16_t accelSampleRate = 416; uint16_t accelBandWidth = 100; };
class LSM6DS3 {
 public:
  SensorSettings settings;
  LSM6DS3(int, int) {}
  int begin() { return 0; }
  float readFloatAccelX() { upd(); return a[0]; }
  float readFloatAccelY() { return a[1]; }
  float readFloatAccelZ() { return a[2]; }
 private:
  float a[3] = {0, 0, 1};
  void upd() { if (sim::accel) sim::accel(a); }
};
