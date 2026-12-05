// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

#if defined(ESP32_PLATFORM) && defined(HAS_TOUCH_UI) && defined(BLE_PIN_CODE) && \
    defined(MULTI_TRANSPORT_COMPANION) && !defined(WADA_WEB) && \
    (defined(HAS_TDECK_TRACKBALL) || defined(TLORA_PAGER))
#define WADA_PET_HIKE 1
#else
#define WADA_PET_HIKE 0
#endif

#if WADA_PET_HIKE
#include <stddef.h>
#include <stdint.h>

namespace pet_hike {
void load();
bool wantsBle();
bool ownsBle();
void beginBle();
void setBleRunning(bool running);
void stackGoingDown();
void loop();
bool lost();
bool ownerKey(uint8_t* key);
bool runCli(const char* command, char* reply, size_t cap, bool bluetooth_enabled);
}  // namespace pet_hike
#endif
