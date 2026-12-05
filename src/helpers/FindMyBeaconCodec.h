// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

#include <stddef.h>
#include <stdint.h>
#include <string.h>

// The public, reverse-engineered Offline Finding advertisement format. This is
// intentionally separate from the radio so it can be checked on a host. The
// corresponding private key stays in the user's location application.
namespace findmy {
constexpr size_t kPublicKeySize = 28;
constexpr size_t kEncodedKeySize = 40;
constexpr size_t kAdvertisementSize = 31;

inline int base64Digit(char c) {
  if (c >= 'A' && c <= 'Z') return c - 'A';
  if (c >= 'a' && c <= 'z') return c - 'a' + 26;
  if (c >= '0' && c <= '9') return c - '0' + 52;
  if (c == '+') return 62;
  if (c == '/') return 63;
  return -1;
}

inline bool validKey(const uint8_t key[kPublicKeySize]) {
  if (!key) return false;
  bool nonzero = false;
  for (size_t i = 0; i < kPublicKeySize; ++i) nonzero |= key[i] != 0;
  if (!nonzero) return false;
  // BLE rejects a static random address whose random bits are all zero or one.
  bool address_zero = (key[0] & 0x3f) == 0;
  bool address_ones = (key[0] & 0x3f) == 0x3f;
  for (size_t i = 1; i < 6; ++i) {
    address_zero &= key[i] == 0;
    address_ones &= key[i] == 0xff;
  }
  return !address_zero && !address_ones;
}

// OpenHaystack's copied advertisement key is a Base64-encoded 28-byte P-224
// public x-coordinate. Reject malformed and non-canonical encodings instead of
// silently accepting a truncated key; leave the previous key untouched.
inline bool decodeKey(const char* text, uint8_t out[kPublicKeySize]) {
  if (!text || !out || strlen(text) != kEncodedKeySize ||
      text[38] != '=' || text[39] != '=') return false;
  uint8_t key[kPublicKeySize];
  size_t n = 0;
  for (size_t i = 0; i < 36; i += 4) {
    const int a = base64Digit(text[i]), b = base64Digit(text[i + 1]);
    const int c = base64Digit(text[i + 2]), d = base64Digit(text[i + 3]);
    if (a < 0 || b < 0 || c < 0 || d < 0) return false;
    key[n++] = (uint8_t)((a << 2) | (b >> 4));
    key[n++] = (uint8_t)((b << 4) | (c >> 2));
    key[n++] = (uint8_t)((c << 6) | d);
  }
  const int a = base64Digit(text[36]), b = base64Digit(text[37]);
  if (a < 0 || b < 0 || (b & 15) != 0) return false;
  key[n++] = (uint8_t)((a << 2) | (b >> 4));
  if (n != kPublicKeySize || !validKey(key)) return false;
  memcpy(out, key, sizeof(key));
  return true;
}

// address[] is in the usual human-readable BLE address order. NimBLE's native
// address is reversed by the radio adapter, not by the wire-format codec.
inline void encodeAdvertisement(const uint8_t key[kPublicKeySize],
                                uint8_t address[6], uint8_t data[kAdvertisementSize]) {
  address[0] = (uint8_t)(key[0] | 0xc0);
  memcpy(address + 1, key + 1, 5);
  const uint8_t header[] = {0x1e, 0xff, 0x4c, 0x00, 0x12, 0x19, 0x00};
  memcpy(data, header, sizeof(header));
  memcpy(data + sizeof(header), key + 6, 22);
  data[29] = (uint8_t)(key[0] >> 6);
  data[30] = 0;
}
}  // namespace findmy
