// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

// These boards have native ESP32-S3 Bluetooth, a directly wakeable button,
// and battery monitoring available without powering up their peripherals.
// The V4 family has no room in its app slots for the beacon; other variants
// need their own power and wake paths validated first.
#if defined(ESP32_PLATFORM) && defined(HAS_TOUCH_UI) && \
    (defined(HAS_TDECK_TRACKBALL) || defined(TLORA_PAGER)) && \
    defined(PIN_USER_BTN) && !defined(WADA_WEB)
#define WADA_FINDMY_BEACON 1
#else
#define WADA_FINDMY_BEACON 0
#endif

#if WADA_FINDMY_BEACON
#include <stddef.h>
#include <stdint.h>
namespace findmy {
enum class ArmResult { Ready, MissingKey, ClockRequired, MotionUnavailable, Error };
bool configured();
bool nativeConfigured();
bool saveKey(const char* base64);
bool saveNative(const uint8_t* data, size_t size);
bool forgetKey();
#if defined(TLORA_PAGER)
bool motionOnly();
bool setMotionOnly(bool enabled);
#endif

// Arm just this shutdown. The key and power-button choice survive timer wakes
// in RTC memory; neither a reset nor a normal button wake re-enters this mode.
// now is trusted UTC, or zero if unavailable. system_now is the ESP32 clock
// used during timer wakes; the Pager's trusted hardware clock can differ.
ArmResult armSleep(bool button_wake, uint32_t now, uint32_t system_now);
void disarmSleep();
bool enableFirstWake();

// Called at the very start of setup(), before board, display or radio startup.
// A timer wake checks whether to beacon and returns to sleep; a user wake continues booting.
void earlyWake(uint32_t now);
}
#endif
