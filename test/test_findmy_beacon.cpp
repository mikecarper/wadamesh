// SPDX-License-Identifier: GPL-3.0-or-later
// Exercises the production codec and sleep controller with fake ESP32 hardware.
// Build on a host with the include path and board flags described in FIND_MY.md.
#include <cassert>
#include <cstdint>
#include <cstdio>
#include <cstring>
#include <vector>

uint32_t fake_now = 0, fake_press_at = UINT32_MAX;
uint32_t fake_epoch = 1700000000;
uint16_t fake_battery_mv = 3800;
bool fake_button_down = false, fake_timer_enabled = false, fake_button_enabled = false;
bool fake_fail_timer = false, fake_ble_started = false, fake_ble_deinitialized = false;
bool fake_fail_advertising = false;
uint64_t fake_timer_us = 0;
int fake_reset = 0, fake_wakeup = 0, fake_holds_released = 0;
int fake_gauge_soc = 50, fake_gauge_reads = 0;
int fake_gauge_addr = -1, fake_gauge_command = -1, fake_wire_sda = -1, fake_wire_scl = -1;
int fake_rtc_offset = 0, fake_rtc_reads = 0;
int fake_adv_own = -1, fake_adv_min = 0, fake_adv_max = 0, fake_adv_conn = -1, fake_adv_disc = -1;
bool fake_gauge_failed = false, fake_rtc_failed = false, fake_rtc_stopped = false;
bool fake_motion_only = false, fake_motion_available = true, fake_motion = false;
int fake_motion_checks = 0, fake_motion_stops = 0;
std::vector<uint8_t> fake_key, fake_native, fake_advertisement, fake_address;
#if defined(TLORA_PAGER)
#include <Wire.h>
FakeWire Wire;
#endif

#include "../src/helpers/esp32/FindMyBeacon.cpp"

static const char* kKey = "AAECAwQFBgcICQoLDA0ODxAREhMUFRYXGBkaGw==";

static void resetFake() {
  findmy::disarmSleep();
  fake_now = 0; fake_epoch = 1700000000; fake_press_at = UINT32_MAX; fake_button_down = false;
  fake_battery_mv = 3800; fake_reset = ESP_RST_DEEPSLEEP;
  fake_wakeup = ESP_SLEEP_WAKEUP_TIMER;
  fake_timer_enabled = fake_button_enabled = fake_fail_timer = false;
  fake_ble_started = fake_ble_deinitialized = fake_fail_advertising = false;
  fake_timer_us = 0; fake_holds_released = 0;
  fake_gauge_soc = 50; fake_gauge_reads = 0; fake_gauge_failed = false;
  fake_gauge_addr = fake_gauge_command = fake_wire_sda = fake_wire_scl = -1;
  fake_rtc_offset = fake_rtc_reads = 0; fake_rtc_failed = fake_rtc_stopped = false;
  fake_motion_only = fake_motion = false;
  fake_motion_available = true;
  fake_motion_checks = fake_motion_stops = 0;
  fake_key.clear(); fake_native.clear(); fake_advertisement.clear(); fake_address.clear();
}

static void sleepOnce() {
  bool slept = false;
  try { findmy::earlyWake(fake_epoch); } catch (const DeepSleep&) { slept = true; }
  assert(slept);
}

static void arm(bool button = true) {
  assert(findmy::saveKey(kKey));
  assert(findmy::configured());
  assert(findmy::armSleep(button, fake_epoch, fake_epoch) == findmy::ArmResult::Ready);
}

static void unhex(const char* hex, uint8_t* out, size_t size) {
  for (size_t i = 0; i < size; ++i) {
    unsigned value;
    assert(std::sscanf(hex + 2 * i, "%2x", &value) == 1);
    out[i] = (uint8_t)value;
  }
}

int main() {
  // Known advertisement vector, with key bytes 0..27. Verify the exact radio
  // bytes as well as strict rejection without overwriting the saved key.
  resetFake();
  uint8_t key[findmy::kPublicKeySize];
  assert(findmy::decodeKey(kKey, key));
  for (int i = 0; i < 28; ++i) assert(key[i] == i);
  assert(findmy::saveKey(kKey));
  const auto saved = fake_key;
  assert(!findmy::saveKey("AAECAwQFBgcICQoLDA0ODxAREhMUFRYXGBkaGw=A"));
  assert(!findmy::saveKey("AAECAwQFBgcICQoLDA0ODxAREhMUFRYXGBkaGx==")); // noncanonical
  assert(!findmy::saveKey("AAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAA=="));
  assert(!findmy::saveKey("AAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAQ==")); // invalid BLE address
  assert(!findmy::saveKey("////////AAAAAAAAAAAAAAAAAAAAAAAAAAAAAA=="));
  assert(!findmy::saveKey("short"));
  assert(fake_key == saved);
  uint8_t address[6], packet[31];
  findmy::encodeAdvertisement(key, address, packet);
  const uint8_t expected_address[] = {0xc0, 1, 2, 3, 4, 5};
  const uint8_t expected_packet[] = {0x1e, 0xff, 0x4c, 0, 0x12, 0x19, 0,
      6, 7, 8, 9, 10, 11, 12, 13, 14, 15, 16, 17, 18, 19, 20, 21, 22,
      23, 24, 25, 26, 27, 0, 0};
  assert(!memcmp(address, expected_address, sizeof(address)));
  assert(!memcmp(packet, expected_packet, sizeof(packet)));
  key[0] = 0x92;
  findmy::encodeAdvertisement(key, address, packet);
  assert(address[0] == 0xd2 && packet[29] == 2);

  // Timer wakes emit a burst, preserve the button, then sleep until the next
  // minute. NimBLE's native random-address order is the reverse of the vector.
  resetFake(); arm();
  assert(findmy::enableFirstWake() && fake_timer_us == 2000000);
  sleepOnce();
  assert(fake_ble_started && fake_ble_deinitialized);
  assert(fake_advertisement == std::vector<uint8_t>(expected_packet, expected_packet + 31));
  const std::vector<uint8_t> native_address = {5, 4, 3, 2, 1, 0xc0};
  assert(fake_address == native_address);
  assert(fake_adv_own == BLE_OWN_ADDR_RANDOM && fake_adv_conn == BLE_GAP_CONN_MODE_NON);
  assert(fake_adv_disc == BLE_GAP_DISC_MODE_NON && fake_adv_min == 160 && fake_adv_max == 160);
  assert(fake_now == 1500);
  assert(fake_button_enabled && fake_timer_enabled);
  assert(fake_timer_us >= 58000000 && fake_timer_us <= 59000000);
  assert(fake_holds_released == 0);
#if defined(TLORA_PAGER)
  assert(fake_gauge_reads == 1);
  assert(fake_wire_sda == 3 && fake_wire_scl == 2);
  assert(fake_gauge_addr == 0x55 && fake_gauge_command == 0x2c);

  // Motion mode polls the hub with Bluetooth cold, then sends one burst for a
  // latched event. Leaving beacon mode disarms the virtual sensor.
  resetFake(); assert(findmy::setMotionOnly(true)); arm();
  assert(findmy::enableFirstWake() && fake_timer_us == 60000000);
  sleepOnce();
  assert(fake_motion_checks == 1 && !fake_ble_started && !fake_ble_deinitialized);
  assert(fake_timer_enabled && fake_button_enabled && fake_timer_us == 60000000);
  fake_motion = true;
  sleepOnce();
  assert(fake_motion_checks == 2 && fake_ble_started && fake_ble_deinitialized);
  fake_ble_started = fake_ble_deinitialized = false;
  fake_now = 0;
  sleepOnce();
  assert(fake_motion_checks == 3 && !fake_ble_started && !fake_ble_deinitialized);
  fake_wakeup = ESP_SLEEP_WAKEUP_EXT0;
  findmy::earlyWake(fake_epoch);
  assert(fake_motion_stops == 1 && fake_holds_released == 1);

  resetFake(); assert(findmy::setMotionOnly(true)); assert(findmy::saveKey(kKey));
  fake_motion_available = false;
  assert(findmy::armSleep(true, fake_epoch, fake_epoch) == findmy::ArmResult::MotionUnavailable);
  assert(!findmy::enableFirstWake());
  resetFake(); arm(); sleepOnce();
#endif

  // A real button wake (or a reset) ends beacon mode and releases the pins.
  fake_wakeup = ESP_SLEEP_WAKEUP_EXT0; fake_ble_started = false;
  findmy::earlyWake(fake_epoch);
  assert(!fake_ble_started && fake_holds_released == 1);
  fake_wakeup = ESP_SLEEP_WAKEUP_TIMER; findmy::earlyWake(fake_epoch);
  assert(!fake_ble_started);

  // A watchdog/software reset must also stop beaconing and release the pins.
  resetFake(); arm(); fake_reset = ESP_RST_SW;
  findmy::earlyWake(fake_epoch);
  assert(!fake_ble_started && fake_holds_released == 1);

  // Pressing the button during the burst also returns to the normal boot.
  resetFake(); arm(); fake_press_at = 200;
  findmy::earlyWake(fake_epoch);
  assert(fake_ble_started && fake_ble_deinitialized && fake_holds_released == 1);

  // Three consecutive low readings stop the timer, while preserving the button
  // and releasing held outputs when that button is eventually pressed.
  resetFake(); arm(); fake_battery_mv = 3300; fake_gauge_soc = 3;
  sleepOnce(); fake_now = 0;
  sleepOnce(); fake_now = 0;
  fake_ble_started = false;
  sleepOnce();
  assert(!fake_ble_started && !fake_timer_enabled && fake_button_enabled);
  fake_wakeup = ESP_SLEEP_WAKEUP_EXT0; findmy::earlyWake(fake_epoch);
  assert(fake_holds_released == 1);

  // A healthy reading resets the consecutive-low counter.
  resetFake(); arm(); fake_battery_mv = 3300; fake_gauge_soc = 3;
  sleepOnce(); fake_now = 0;
  sleepOnce(); fake_now = 0;
  fake_battery_mv = 3800; fake_gauge_soc = 50;
  sleepOnce(); fake_now = 0;
  fake_battery_mv = 3300; fake_gauge_soc = 3;
  sleepOnce(); fake_now = 0;
  sleepOnce();
  assert(fake_timer_enabled);

#if defined(TLORA_PAGER)
  // An unavailable gauge is not interpreted as an empty battery.
  resetFake(); arm(); fake_gauge_failed = true;
  sleepOnce(); fake_now = 0;
  sleepOnce(); fake_now = 0;
  sleepOnce();
  assert(fake_ble_started && fake_timer_enabled);
#endif

  // An advertising failure still goes back to sleep and retries next minute.
  resetFake(); arm(false); fake_fail_advertising = true; fake_button_down = true;
  sleepOnce();
  assert(fake_ble_deinitialized && fake_timer_enabled && !fake_button_enabled);

  // A timer-arming failure returns to normal boot, never trapping the unit.
  resetFake(); arm(); fake_fail_timer = true;
  findmy::earlyWake(fake_epoch);
  assert(fake_holds_released == 1);
  fake_fail_timer = false; fake_ble_started = false; findmy::earlyWake(fake_epoch);
  assert(!fake_ble_started);

  resetFake(); arm();
  assert(findmy::forgetKey() && !findmy::configured());

  // Native Find My: import a registered-format public point and rolling seed,
  // reject an unsynchronized clock, rotate after 15 minutes, and checkpoint on wake.
  resetFake();
  findmy::NativeKey native = {};
  native.paired_at = fake_epoch;
  unhex("0422934cf40242b419c1b96193b0c32762616607c561192ae552544eb9"
        "2cf22f4f214ad541bd061e0dd360b7c9c924d784b56cdd2a832f260d",
        native.public_point, sizeof(native.public_point));
  for (int i = 0; i < 32; ++i) native.seed[i] = (uint8_t)i;
  uint8_t native_file[findmy::kNativeFileSize];
  assert(findmy::encodeNative(native, native_file));
  assert(findmy::saveNative(native_file, sizeof(native_file)));
  assert(findmy::nativeConfigured() && findmy::configured());
  const auto saved_native = fake_native;
  native_file[13] ^= 1;
  assert(!findmy::saveNative(native_file, sizeof(native_file)) && fake_native == saved_native);
  assert(findmy::armSleep(true, 0, fake_epoch) == findmy::ArmResult::ClockRequired);
#if defined(TLORA_PAGER)
  fake_rtc_offset = 30;
  assert(findmy::armSleep(true, fake_epoch + 30, fake_epoch) == findmy::ArmResult::Ready);
#else
  assert(findmy::armSleep(true, fake_epoch, fake_epoch) == findmy::ArmResult::Ready);
#endif
  sleepOnce();
  uint8_t native_x[28], rolling_address[6], native_packet[31];
  unhex("30de7af458fba6fd33be2dbd1130995cb6a8644db0cdc44eb0fcf2ee", native_x, 28);
  findmy::encodeAdvertisement(native_x, rolling_address, native_packet);
  assert(fake_advertisement == std::vector<uint8_t>(native_packet, native_packet + 31));
  fake_now = 0;
#if defined(TLORA_PAGER)
  // The internal clock lost 30 seconds; the crystal clock reaches the boundary.
  fake_epoch += 870;
#else
  fake_epoch += 900;
#endif
  sleepOnce();
  unhex("6213e86f3f8b9ca9038396ecb8c7de0a61461da79752af4610d38950", native_x, 28);
  findmy::encodeAdvertisement(native_x, rolling_address, native_packet);
  assert(fake_advertisement == std::vector<uint8_t>(native_packet, native_packet + 31));
  assert(fake_native == saved_native);  // no flash writes on timer wakes
  fake_wakeup = ESP_SLEEP_WAKEUP_EXT0; findmy::earlyWake(fake_epoch);
  assert(findmy::decodeNative(fake_native.data(), fake_native.size(), native));
  assert(native.index == 1);
  assert(findmy::armSleep(true, fake_epoch - 900, fake_epoch) == findmy::ArmResult::ClockRequired);
  assert(findmy::saveKey(kKey) && !findmy::nativeConfigured() && fake_native.empty());
  assert(findmy::forgetKey() && !findmy::configured());

#if defined(TLORA_PAGER)
  // Quiet checkpoints carry the trusted time across a key boundary. The next
  // motion burst must use the current rolling key without an idle transmission.
  resetFake();
  assert(findmy::saveNative(saved_native.data(), saved_native.size()));
  assert(findmy::setMotionOnly(true));
  assert(findmy::armSleep(true, fake_epoch, fake_epoch) == findmy::ArmResult::Ready);
  for (int i = 0; i < 15; ++i) {
    fake_epoch += 60;
    sleepOnce();
    assert(!fake_ble_started && fake_now == 0);
  }
  fake_motion = true;
  fake_epoch += 60;
  sleepOnce();
  assert(fake_ble_started && fake_advertisement == std::vector<uint8_t>(native_packet, native_packet + 31));
  assert(fake_native == saved_native);

  // A briefly unavailable clock uses the last offset. Prolonged failure exits
  // beacon mode instead of transmitting stale keys indefinitely.
  resetFake();
  native = {}; native.paired_at = fake_epoch;
  unhex("0422934cf40242b419c1b96193b0c32762616607c561192ae552544eb9"
        "2cf22f4f214ad541bd061e0dd360b7c9c924d784b56cdd2a832f260d",
        native.public_point, sizeof(native.public_point));
  for (int i = 0; i < 32; ++i) native.seed[i] = (uint8_t)i;
  assert(findmy::encodeNative(native, native_file));
  assert(findmy::saveNative(native_file, sizeof(native_file)));
  assert(findmy::armSleep(true, fake_epoch, fake_epoch) == findmy::ArmResult::Ready);
  sleepOnce();
  assert(fake_rtc_reads == 2);
  fake_rtc_failed = true;
  for (int i = 0; i < 15; ++i) { fake_epoch += 60; fake_now = 0; sleepOnce(); }
  fake_epoch += 60; fake_now = 0; fake_ble_started = false;
  findmy::earlyWake(fake_epoch);
  assert(!fake_ble_started && fake_holds_released == 1);
#endif
  std::puts("Find My beacon tests passed");
}
