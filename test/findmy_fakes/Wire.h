#pragma once
#include <cstdint>
#include "../../src/helpers/HwRtcCodec.h"
extern uint32_t fake_epoch;
extern int fake_gauge_soc, fake_gauge_reads;
extern int fake_gauge_addr, fake_gauge_command, fake_wire_sda, fake_wire_scl;
extern int fake_rtc_offset, fake_rtc_reads;
extern bool fake_gauge_failed, fake_rtc_failed, fake_rtc_stopped;
enum { SDA = 3, SCL = 2 };
class FakeWire {
  int byte_index = 0;
  uint8_t address = 0, reg = 0, bytes[7] = {};
 public:
  bool begin(int sda, int scl) { fake_wire_sda = sda; fake_wire_scl = scl; return true; }
  void end() {}
  void setTimeOut(int) {}
  void beginTransmission(uint8_t device) {
    address = device;
    if (device == 0x55) { fake_gauge_addr = device; ++fake_gauge_reads; }
    if (device == 0x51) ++fake_rtc_reads;
  }
  void write(uint8_t command) { reg = command; if (address == 0x55) fake_gauge_command = command; }
  int endTransmission(bool) { return (address == 0x55 ? fake_gauge_failed : fake_rtc_failed) ? 1 : 0; }
  int requestFrom(uint8_t device, uint8_t count) {
    byte_index = 0;
    if (device == 0x55) {
      if (fake_gauge_failed) return 0;
      bytes[0] = fake_gauge_soc & 255; bytes[1] = fake_gauge_soc >> 8;
    } else if (device == 0x51) {
      if (fake_rtc_failed) return 0;
      if (reg == 0) bytes[0] = fake_rtc_stopped ? 0x20 : 0;
      else if (reg == 4) hwRtcEncodeTime((uint32_t)((int64_t)fake_epoch + fake_rtc_offset), bytes);
      else return 0;
    } else return 0;
    return count;
  }
  int read() { return byte_index < 7 ? bytes[byte_index++] : -1; }
};
extern FakeWire Wire;
