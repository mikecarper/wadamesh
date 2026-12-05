#pragma once
#include <cstdint>
#include <cstring>
extern uint32_t fake_now;
extern uint32_t fake_press_at;
extern uint16_t fake_battery_mv;
inline uint32_t millis() { return fake_now; }
inline void delay(uint32_t ms) { fake_now += ms; }
inline void analogReadResolution(int) {}
inline void analogSetPinAttenuation(int, int) {}
inline uint32_t analogReadMilliVolts(int) {
#if defined(HAS_TDECK_TRACKBALL)
  return (uint32_t)(fake_battery_mv / 2.037f);
#else
  return (uint32_t)(fake_battery_mv / 5.07f);
#endif
}
inline int analogRead(int) { return (int)(fake_battery_mv / (5.42f * 3300.0f) * 1024); }
inline void pinMode(int, int) {}
inline void digitalWrite(int, int) {}
enum { OUTPUT, HIGH, LOW, ADC_2_5db };
