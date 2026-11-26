#pragma once
#include "Arduino.h"
#include <vector>
#define UUID16_SVC_HEALTH_THERMOMETER 0x1809
#define UUID16_CHR_TEMPERATURE_MEASUREMENT 0x2A1C
#define CHR_PROPS_READ 0x02
#define CHR_PROPS_WRITE_WO_RESP 0x04
#define CHR_PROPS_WRITE 0x08
#define CHR_PROPS_NOTIFY 0x10
#define CHR_PROPS_INDICATE 0x20
enum SecureMode_t { SECMODE_NO_ACCESS, SECMODE_OPEN };
#define BANDWIDTH_MAX 3
#define BLE_GAP_ADV_FLAGS_LE_ONLY_GENERAL_DISC_MODE 0x06
class BLECharacteristic;
typedef void (*write_cb_t)(uint16_t, BLECharacteristic*, uint8_t*, uint16_t);
namespace sim { extern std::function<void(const char* nome, const uint8_t*, uint16_t)> bleTx; }
class BLEService {
 public:
  BLEService(uint16_t u) : u16(u) {}
  BLEService(const uint8_t*) {}
  int begin() { return 0; }
  uint16_t u16 = 0;
};
class BLECharacteristic {
 public:
  BLECharacteristic(uint16_t u) : u16(u) {}
  BLECharacteristic(const uint8_t* u) : u128(u) {}
  void setProperties(uint8_t) {}
  void setPermission(SecureMode_t, SecureMode_t) {}
  void setFixedLen(uint16_t n) { fixed = n; }
  void setMaxLen(uint16_t) {}
  void setWriteCallback(write_cb_t c) { cb = c; }
  int begin() { return 0; }
  uint16_t write(const void* b, uint16_t n) { chk(n); return n; }
  bool notify(const void* b, uint16_t n) { chk(n); if (sim::bleTx) sim::bleTx(u16 ? "hts" : "status", (const uint8_t*)b, n); return true; }
  bool indicate(const void* b, uint16_t n) { return notify(b, n); }
  void simWrite(const char* t) { if (cb) cb(0, this, (uint8_t*)t, (uint16_t)strlen(t)); }
  uint16_t fixed = 0;
 private:
  void chk(uint16_t n) { if (fixed && n != fixed) { fprintf(stderr, "ERRO BLE: tamanho %u != fixo %u\n", n, fixed); abort(); }
                         if (n > 20) { fprintf(stderr, "AVISO BLE: %u bytes > 20 (MTU padrão)\n", n); } }
  uint16_t u16 = 0; const uint8_t* u128 = nullptr; write_cb_t cb = nullptr;
};
class BLEBas { public: int begin() { return 0; } bool write(uint8_t) { return true; } bool notify(uint8_t) { return true; } };
struct AdvMock {
  void addFlags(uint8_t) {} void addTxPower() {} void addService(BLEService&) {} void addName() {}
  void restartOnDisconnect(bool) {} void setInterval(uint16_t, uint16_t) {} void setFastTimeout(uint16_t) {} void start(uint16_t) {}
};
struct BluefruitMock {
  AdvMock Advertising, ScanResponse;
  void configPrphBandwidth(int) {} bool begin() { return true; } void setTxPower(int) {} void setName(const char*) {}
  bool connected() { return true; }
};
extern BluefruitMock Bluefruit;
