#pragma once
enum { ESP_RST_POWERON, ESP_RST_DEEPSLEEP, ESP_RST_SW };
extern int fake_reset;
inline int esp_reset_reason() { return fake_reset; }
