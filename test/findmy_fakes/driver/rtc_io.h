#pragma once
#include "gpio.h"
#include <cstdint>
extern uint32_t fake_now, fake_press_at;
extern bool fake_button_down;
enum { RTC_GPIO_MODE_INPUT_ONLY };
inline int rtc_gpio_get_level(gpio_num_t) { return fake_button_down || fake_now >= fake_press_at ? 0 : 1; }
inline int rtc_gpio_init(gpio_num_t) { return 0; }
inline int rtc_gpio_set_direction(gpio_num_t, int) { return 0; }
inline int rtc_gpio_pullup_en(gpio_num_t) { return 0; }
inline int rtc_gpio_pulldown_dis(gpio_num_t) { return 0; }
