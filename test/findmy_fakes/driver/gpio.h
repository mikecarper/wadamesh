#pragma once
using gpio_num_t = int;
extern int fake_holds_released;
inline int gpio_deep_sleep_hold_dis() { ++fake_holds_released; return 0; }
inline void gpio_deep_sleep_hold_en() {}
inline int gpio_hold_dis(gpio_num_t) { return 0; }
