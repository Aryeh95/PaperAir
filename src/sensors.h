#pragma once
// The SEN66 (particles, CO2, VOC, NOx, temperature, humidity) and the optional SFA40
// (formaldehyde), on I2C: M5Unified's In_I2C on PaperDIY, or Arduino Wire on EE05.
#if defined(BOARD_XIAO_EE05)
#include <Wire.h>
using SensorI2C = TwoWire;
#else
#include <M5Unified.h>
using SensorI2C = m5::I2C_Class;
#endif

#include "sensirion.h"

class SensirionDevice {
 public:
  SensirionDevice(SensorI2C &bus, uint8_t address) : bus_(bus), address_(address) {}

  // Sends a 16-bit command, then any argument words with their checksums
  bool command(uint16_t cmd, const uint16_t *args = nullptr, size_t n = 0);
  // Reads `words` 16-bit values; false if the device doesn't answer or a checksum is wrong
  bool read(uint16_t *out, size_t words);
  // command, wait, read
  bool query(uint16_t cmd, uint32_t wait_ms, uint16_t *out, size_t words);

 private:
  SensorI2C &bus_;
  uint8_t address_;
};

class Sen66 {
 public:
  explicit Sen66(SensorI2C &bus) : dev_(bus, 0x6B) {}
  // Starts measuring; false if there's no SEN66. With `voc_state`, the VOC algorithm carries on from
  // that state instead of learning the room again.
  bool begin(const uint16_t *voc_state = nullptr);
  bool read(air::Sen66Values &out);   // true when a new reading came in (once a second)
  bool voc_state(uint16_t out[4]);    // what the VOC algorithm has learnt so far
  bool status(uint32_t &out);         // the fault flags since the last call (air::sen66_fault)
  bool started() const { return started_; }
  void reset() { started_ = false; }

 private:
  SensirionDevice dev_;
  bool started_ = false;
};

class Sfa40 {
 public:
  explicit Sfa40(SensorI2C &bus) : dev_(bus, 0x5D) {}
  bool begin();                       // false if there's no SFA40
  bool read(air::Sfa40Values &out);
  bool found() const { return found_; }
  void reset() { found_ = false; }

 private:
  SensirionDevice dev_;
  bool found_ = false;
};
