#pragma once
#include "Arduino.h"
struct TwoWire { void begin() {} void setClock(uint32_t) {} };
extern TwoWire Wire;
