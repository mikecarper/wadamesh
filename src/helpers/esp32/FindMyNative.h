// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

#include "FindMyBeacon.h"
#if WADA_FINDMY_BEACON
#include <stddef.h>
#include <stdint.h>

namespace findmy {
// The device receives the master *public* point and the primary rolling
// secret, never the private master key used to decrypt location reports.
struct NativeKey {
  uint32_t paired_at;
  uint32_t index;
  uint8_t public_point[57];
  uint8_t seed[32];
};

constexpr size_t kNativeFileSize = 109;
constexpr uint32_t kNativePeriodSeconds = 900;

bool decodeNative(const uint8_t* data, size_t size, NativeKey& out);
bool encodeNative(const NativeKey& key, uint8_t out[kNativeFileSize]);
bool nativeIndexAt(const NativeKey& key, uint32_t now, uint32_t& index);
bool advanceNative(NativeKey& key, uint32_t now, uint8_t public_x[28],
                   void (*yield_fn)() = nullptr);
}  // namespace findmy
#endif
