#pragma once
#include "Arduino.h"
#define U8G2_R0 0
#define U8X8_PIN_NONE 255
extern const uint8_t u8g2_font_logisoso16_tf[], u8g2_font_5x7_tf[];
struct U8G2_SSD1306_72X40_ER_F_HW_I2C {
  U8G2_SSD1306_72X40_ER_F_HW_I2C(int, int) {}
  bool begin() { return true; } void setPowerSave(int) {} void clearBuffer() {} void sendBuffer() {}
  void setFont(const uint8_t*) {} void drawStr(int, int, const char*) {}
};
