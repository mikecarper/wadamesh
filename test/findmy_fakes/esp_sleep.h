#pragma once
#include <cstdint>
using esp_err_t = int;
constexpr int ESP_OK = 0;
enum { ESP_SLEEP_WAKEUP_ALL, ESP_SLEEP_WAKEUP_EXT0, ESP_SLEEP_WAKEUP_TIMER };
extern int fake_wakeup;
extern bool fake_timer_enabled, fake_button_enabled, fake_fail_timer;
extern uint64_t fake_timer_us;
struct DeepSleep {};
inline int esp_sleep_get_wakeup_cause() { return fake_wakeup; }
inline esp_err_t esp_sleep_disable_wakeup_source(int) { fake_timer_enabled = fake_button_enabled = false; return ESP_OK; }
inline esp_err_t esp_sleep_enable_timer_wakeup(uint64_t us) {
  if (fake_fail_timer) return 1;
  fake_timer_enabled = true; fake_timer_us = us; return ESP_OK;
}
inline esp_err_t esp_sleep_enable_ext0_wakeup(int, int) { fake_button_enabled = true; return ESP_OK; }
inline void esp_deep_sleep_start() { throw DeepSleep(); }
