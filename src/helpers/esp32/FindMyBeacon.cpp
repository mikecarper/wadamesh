// SPDX-License-Identifier: GPL-3.0-or-later
#include "FindMyBeacon.h"

#if WADA_FINDMY_BEACON
#include "../FindMyBeaconCodec.h"
#include "FindMyNative.h"
#include <Arduino.h>
#include <Preferences.h>
#include <NimBLEDevice.h>
#include <driver/gpio.h>
#include <driver/rtc_io.h>
#include <esp_attr.h>
#include <esp_sleep.h>
#include <esp_system.h>
#include <mbedtls/platform_util.h>
#if defined(TLORA_PAGER)
#include <Wire.h>
#include "../HwRtcCodec.h"
#include "PagerImu.h"
#endif

namespace findmy {
namespace {
constexpr uint32_t kMagic = 0x464d424fu;  // FMBO, motion-aware sleep layout
constexpr uint64_t kPeriodUs = 60000000ULL;
constexpr uint32_t kBurstMs = 1500;
constexpr uint16_t kLowBatteryMv = 3400;
constexpr uint8_t kLowReadings = 3;

// Written once on intentional power-off, read without flash on timer wakes.
// A reset other than a deep-sleep timer wake clears it before normal startup.
struct SleepState {
  uint32_t magic;
  uint32_t inverse;
  uint8_t key[kPublicKeySize];
  uint8_t button_wake;
  uint8_t low_readings;
  uint8_t native;
  uint8_t rtc_failures;
  uint8_t motion_sensor;
  uint32_t last_epoch;
  uint32_t last_system;
  int64_t rtc_offset;
  NativeKey rolling;
};
// NOINIT also preserves the marker on a software/watchdog reset, so the next
// normal boot can release held pins after an interrupted beacon wake.
RTC_NOINIT_ATTR SleepState s_sleep;

bool armed() { return s_sleep.magic == kMagic && s_sleep.inverse == ~kMagic; }

bool loadNative(Preferences& prefs, NativeKey& key) {
  uint8_t data[kNativeFileSize];
  const bool ok = prefs.getBytesLength("native") == sizeof(data) &&
                  prefs.getBytes("native", data, sizeof(data)) == sizeof(data) &&
                  decodeNative(data, sizeof(data), key);
  mbedtls_platform_zeroize(data, sizeof(data));
  return ok;
}

bool writeNative(Preferences& prefs, const NativeKey& key) {
  uint8_t data[kNativeFileSize];
  const bool ok = encodeNative(key, data) &&
                  prefs.putBytes("native", data, sizeof(data)) == sizeof(data);
  mbedtls_platform_zeroize(data, sizeof(data));
  return ok;
}

// Save progress on a user/reset wake, not on every minute of deep sleep.
void checkpointNative() {
  if (!s_sleep.native) return;
  Preferences prefs;
  if (!prefs.begin("findmy", false)) return;
  NativeKey stored = {};
  if (loadNative(prefs, stored) && stored.paired_at == s_sleep.rolling.paired_at &&
      !memcmp(stored.public_point, s_sleep.rolling.public_point, sizeof(stored.public_point)) &&
      stored.index < s_sleep.rolling.index)
    writeNative(prefs, s_sleep.rolling);
  mbedtls_platform_zeroize(&stored, sizeof(stored));
  prefs.end();
}

void releaseHolds() {
  gpio_deep_sleep_hold_dis();
  gpio_hold_dis((gpio_num_t)PIN_TFT_LEDA_CTL);
  gpio_hold_dis((gpio_num_t)P_LORA_NSS);
}

bool buttonDown() {
  return s_sleep.button_wake && rtc_gpio_get_level((gpio_num_t)PIN_USER_BTN) == 0;
}

// Read the Pager's crystal-backed calendar without starting the board. Its
// internal RTC can drift by minutes per day, which would break key rotation.
#if defined(TLORA_PAGER)
bool readPagerClock(uint32_t& epoch) {
  auto read = [](uint8_t reg, uint8_t* out, uint8_t n) {
    Wire.beginTransmission(0x51);
    Wire.write(reg);
    if (Wire.endTransmission(false) != 0 || Wire.requestFrom((uint8_t)0x51, n) != n) return false;
    for (uint8_t i = 0; i < n; ++i) {
      const int byte = Wire.read();
      if (byte < 0) return false;
      out[i] = (uint8_t)byte;
    }
    return true;
  };
  uint8_t control = 0, calendar[7];
  if (!read(0x00, &control, 1) || (control & 0x22) || !read(0x04, calendar, 7)) return false;
  HwRtcStatus status;
  return hwRtcDecodeTime(calendar, 1577836799UL, 4102444799UL, epoch, status);
}
#endif

// Read only the gauge/divider and (for a native Pager tracker) its clock:
// board.begin() would power the screen, GPS and other peripherals on every
// minute. A missing battery reading is unknown, not empty.
int batteryLow(uint32_t* hardware_time, bool& should_beacon) {
  should_beacon = s_sleep.motion_sensor == 0;
#if defined(TLORA_PAGER)
  // BQ27220 RelativeStateOfCharge(), 0x2c/0x2d (TI SLUUBD4A). The gauge
  // remains battery-powered, even with the XL9555's other rails turned off.
  if (!Wire.begin(SDA, SCL)) return -1;
  Wire.setTimeOut(50);
  Wire.beginTransmission(0x55);
  Wire.write((uint8_t)0x2c);
  int soc = -1;
  if (Wire.endTransmission(false) == 0 && Wire.requestFrom((uint8_t)0x55, (uint8_t)2) == 2) {
    const int lo = Wire.read(), hi = Wire.read();
    if (lo >= 0 && hi >= 0) {
      const int value = lo | (hi << 8);
      if (value <= 100) soc = value;
    }
  }
  if (hardware_time) (void)readPagerClock(*hardware_time);
  if (s_sleep.motion_sensor) should_beacon = pagerImuPollBeaconMotion(s_sleep.motion_sensor);
  Wire.end();
  return soc < 0 ? -1 : soc <= 3;
#else
  (void)hardware_time;
  uint16_t mv;
  analogReadResolution(12);
  uint32_t sum = 0;
  for (int i = 0; i < 8; ++i) sum += analogReadMilliVolts(4);
  mv = (uint16_t)(2.037f * (sum / 8));
  return mv < 2000 ? -1 : mv <= kLowBatteryMv;
#endif
}

bool setWakeSources(bool timer, uint64_t wait_us) {
  // After a deep-sleep reset the software wake-source list can already be
  // empty, for which the IDF returns ESP_ERR_INVALID_STATE.
  esp_sleep_disable_wakeup_source(ESP_SLEEP_WAKEUP_ALL);
  if (s_sleep.button_wake) {
    const gpio_num_t pin = (gpio_num_t)PIN_USER_BTN;
    if (rtc_gpio_init(pin) != ESP_OK ||
        rtc_gpio_set_direction(pin, RTC_GPIO_MODE_INPUT_ONLY) != ESP_OK ||
        rtc_gpio_pullup_en(pin) != ESP_OK ||
        rtc_gpio_pulldown_dis(pin) != ESP_OK ||
        esp_sleep_enable_ext0_wakeup(pin, 0) != ESP_OK) return false;
  }
  return !timer || esp_sleep_enable_timer_wakeup(wait_us) == ESP_OK;
}

// A non-connectable 31-byte advertisement, using the key-derived random BLE
// address. NimBLE stores addresses in reverse of the displayed byte order.
bool startBeacon() {
  uint8_t address[6], native[6], data[kAdvertisementSize];
  encodeAdvertisement(s_sleep.key, address, data);
  for (int i = 0; i < 6; ++i) native[i] = address[5 - i];
  NimBLEDevice::init("");
  if (ble_hs_id_set_rnd(native) != 0 || ble_gap_adv_set_data(data, sizeof(data)) != 0)
    return false;
  ble_gap_adv_params params = {};
  params.conn_mode = BLE_GAP_CONN_MODE_NON;
  params.disc_mode = BLE_GAP_DISC_MODE_NON;
  params.itvl_min = 160;  // 100 ms: several chances to hear each short burst
  params.itvl_max = 160;
  return ble_gap_adv_start(BLE_OWN_ADDR_RANDOM, nullptr, BLE_HS_FOREVER,
                           &params, nullptr, nullptr) == 0;
}
}  // namespace

bool configured() {
  Preferences prefs;
  if (!prefs.begin("findmy", true)) return false;
  if (prefs.isKey("native")) {
    NativeKey key = {};
    const bool ok = loadNative(prefs, key);
    mbedtls_platform_zeroize(&key, sizeof(key));
    prefs.end();
    return ok;
  }
  uint8_t key[kPublicKeySize];
  const bool ok = prefs.getBytesLength("public") == sizeof(key) &&
                  prefs.getBytes("public", key, sizeof(key)) == sizeof(key);
  prefs.end();
  return ok && validKey(key);
}

bool nativeConfigured() {
  Preferences prefs;
  if (!prefs.begin("findmy", true)) return false;
  NativeKey key = {};
  const bool ok = loadNative(prefs, key);
  mbedtls_platform_zeroize(&key, sizeof(key));
  prefs.end();
  return ok;
}

bool saveKey(const char* base64) {
  uint8_t key[kPublicKeySize];
  if (!decodeKey(base64, key)) return false;
  Preferences prefs;
  if (!prefs.begin("findmy", false)) return false;
  bool ok = prefs.putBytes("public", key, sizeof(key)) == sizeof(key);
  if (ok && prefs.isKey("native")) ok = prefs.remove("native");
  prefs.end();
  return ok;
}

bool saveNative(const uint8_t* data, size_t size) {
  NativeKey key = {};
  if (!decodeNative(data, size, key)) return false;
  Preferences prefs;
  if (!prefs.begin("findmy", false)) {
    mbedtls_platform_zeroize(&key, sizeof(key));
    return false;
  }
  const bool ok = writeNative(prefs, key);
  mbedtls_platform_zeroize(&key, sizeof(key));
  prefs.end();
  return ok;
}

bool forgetKey() {
  Preferences prefs;
  if (!prefs.begin("findmy", false)) return false;
  const bool ok = prefs.clear();
  prefs.end();
  return ok;
}

#if defined(TLORA_PAGER)
bool motionOnly() {
  Preferences prefs;
  if (!prefs.begin("findmy", true)) return false;
  const bool enabled = prefs.getBool("motion", false);
  prefs.end();
  return enabled;
}

bool setMotionOnly(bool enabled) {
  Preferences prefs;
  if (!prefs.begin("findmy", false)) return false;
  const bool ok = prefs.putBool("motion", enabled) != 0;
  prefs.end();
  return ok;
}
#endif

ArmResult armSleep(bool button_wake, uint32_t now, uint32_t system_now) {
  disarmSleep();
  Preferences prefs;
  if (!prefs.begin("findmy", false)) return ArmResult::Error;
  ArmResult result = ArmResult::Ready;
  if (prefs.isKey("native")) {
    if (!loadNative(prefs, s_sleep.rolling)) result = ArmResult::Error;
    else {
      uint32_t index;
      if (!now || !nativeIndexAt(s_sleep.rolling, now, index)) result = ArmResult::ClockRequired;
      else if (!advanceNative(s_sleep.rolling, now, s_sleep.key, [] { delay(1); }) ||
               !writeNative(prefs, s_sleep.rolling)) result = ArmResult::Error;
      else s_sleep.native = 1;
    }
  } else {
    const bool ok = prefs.getBytesLength("public") == sizeof(s_sleep.key) &&
                    prefs.getBytes("public", s_sleep.key, sizeof(s_sleep.key)) == sizeof(s_sleep.key);
    if (!ok || !validKey(s_sleep.key)) result = ArmResult::MissingKey;
  }
  prefs.end();
  if (result != ArmResult::Ready) { disarmSleep(); return result; }
#if defined(TLORA_PAGER)
  if (motionOnly()) {
    s_sleep.motion_sensor = pagerImuArmBeaconMotion();
    if (!s_sleep.motion_sensor) {
      disarmSleep();
      return ArmResult::MotionUnavailable;
    }
  }
#endif
  s_sleep.button_wake = button_wake ? 1 : 0;
  s_sleep.low_readings = 0;
  s_sleep.rtc_failures = 0;
  s_sleep.last_epoch = now;
  s_sleep.last_system = system_now;
  s_sleep.rtc_offset = (int64_t)now - system_now;
  s_sleep.inverse = ~kMagic;
  s_sleep.magic = kMagic;  // publish last
  return ArmResult::Ready;
}

void disarmSleep() {
#if defined(TLORA_PAGER)
  if (armed() && s_sleep.motion_sensor) pagerImuStopBeaconMotion(s_sleep.motion_sensor);
#endif
  s_sleep.motion_sensor = 0;
  s_sleep.magic = 0;
  s_sleep.inverse = 0;
  s_sleep.native = 0;
  mbedtls_platform_zeroize(s_sleep.key, sizeof(s_sleep.key));
  mbedtls_platform_zeroize(&s_sleep.rolling, sizeof(s_sleep.rolling));
}

bool enableFirstWake() {
  const uint64_t wait_us = s_sleep.motion_sensor ? kPeriodUs : 2000000ULL;
  return armed() && esp_sleep_enable_timer_wakeup(wait_us) == ESP_OK;
}

void earlyWake(uint32_t now) {
  if (!armed()) return;
  if (esp_reset_reason() != ESP_RST_DEEPSLEEP ||
      esp_sleep_get_wakeup_cause() != ESP_SLEEP_WAKEUP_TIMER || buttonDown()) {
    checkpointNative();
    disarmSleep();
    releaseHolds();
    return;
  }

  uint32_t hardware_time = 0;
  bool should_beacon;
  const int low = batteryLow(s_sleep.native ? &hardware_time : nullptr, should_beacon);
  if (low > 0) {
    if (s_sleep.low_readings < kLowReadings) ++s_sleep.low_readings;
  } else {
    s_sleep.low_readings = 0;
  }
  if (s_sleep.low_readings >= kLowReadings) {
    // Preserve the button wake but stop the minute timer when the pack is low.
    const bool wake_ok = setWakeSources(false, 0);
#if defined(TLORA_PAGER)
    if (s_sleep.motion_sensor) {
      pagerImuStopBeaconMotion(s_sleep.motion_sensor);
      s_sleep.motion_sensor = 0;
    }
#endif
    // Keep the marker until a button/reset wake releases the held outputs.
    if (wake_ok) {
      gpio_deep_sleep_hold_en();
      esp_deep_sleep_start();
    }
    checkpointNative();
    disarmSleep();
    releaseHolds();
    return;
  }

  if (s_sleep.native) {
    const uint32_t system_time = now;
#if defined(TLORA_PAGER)
    const bool rtc_ok = hardware_time &&
        (uint64_t)hardware_time + 2 >= s_sleep.last_epoch &&
        hardware_time <= (uint64_t)s_sleep.last_epoch + 7200 &&
        !(hardware_time <= s_sleep.last_epoch && system_time > (uint64_t)s_sleep.last_system + 30);
    if (rtc_ok) {
      s_sleep.rtc_offset = (int64_t)hardware_time - system_time;
      s_sleep.rtc_failures = 0;
      now = hardware_time;
    } else {
      if (s_sleep.rtc_failures < 16) ++s_sleep.rtc_failures;
      const int64_t estimated = (int64_t)system_time + s_sleep.rtc_offset;
      now = estimated > 0 && estimated <= UINT32_MAX ? (uint32_t)estimated : 0;
    }
#endif
    if (now < s_sleep.last_epoch && s_sleep.last_epoch - now <= 2) now = s_sleep.last_epoch;
    uint32_t index;
    if (s_sleep.rtc_failures >= 16 || now < s_sleep.last_epoch ||
        now > (uint64_t)s_sleep.last_epoch + 7200 ||
        !nativeIndexAt(s_sleep.rolling, now, index) ||
        (should_beacon && index != s_sleep.rolling.index &&
         !advanceNative(s_sleep.rolling, now, s_sleep.key, [] { delay(1); }))) {
      checkpointNative();
      disarmSleep();
      releaseHolds();
      return;
    }
    s_sleep.last_epoch = now;
    s_sleep.last_system = system_time;
  }
  if (should_beacon) {
    const bool started = startBeacon();
    const uint32_t until = millis() + kBurstMs;
    while (started && (int32_t)(millis() - until) < 0 && !buttonDown()) delay(20);
    if (started) ble_gap_adv_stop();
    NimBLEDevice::deinit(true);
  }
  if (buttonDown()) {
    checkpointNative();
    disarmSleep();
    releaseHolds();
    return;
  }
  // millis() includes the wake's startup and burst, keeping consecutive starts
  // close to a minute apart instead of adding the burst to every interval.
  const uint64_t elapsed_us = (uint64_t)millis() * 1000ULL;
  const uint64_t wait_us = elapsed_us < kPeriodUs ? kPeriodUs - elapsed_us : 1000000ULL;
  if (!setWakeSources(true, wait_us)) {
    checkpointNative();
    disarmSleep();
    releaseHolds();
    return;
  }
  gpio_deep_sleep_hold_en();
  esp_deep_sleep_start();
}
}  // namespace findmy
#endif
