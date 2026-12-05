// SPDX-License-Identifier: GPL-3.0-or-later
// Exercise the production P-224 and key-rotation code with real mbedTLS.
#include "../src/helpers/esp32/FindMyNative.h"
#include <cassert>
#include <cstdint>
#include <cstdio>
#include <cstring>

static void unhex(const char* hex, uint8_t* out, size_t size) {
  for (size_t i = 0; i < size; ++i) {
    unsigned value;
    assert(std::sscanf(hex + 2 * i, "%2x", &value) == 1);
    out[i] = (uint8_t)value;
  }
}

static bool equalsHex(const uint8_t* data, size_t size, const char* hex) {
  uint8_t expected[57] = {};
  assert(size <= sizeof(expected));
  unhex(hex, expected, size);
  return !std::memcmp(data, expected, size);
}

int main() {
  findmy::NativeKey initial = {};
  initial.paired_at = 1700000000;
  unhex("0422934cf40242b419c1b96193b0c32762616607c561192ae552544eb9"
        "2cf22f4f214ad541bd061e0dd360b7c9c924d784b56cdd2a832f260d",
        initial.public_point, sizeof(initial.public_point));
  for (int i = 0; i < 32; ++i) initial.seed[i] = (uint8_t)i;

  uint8_t file[findmy::kNativeFileSize];
  assert(findmy::encodeNative(initial, file));
  findmy::NativeKey decoded = {};
  assert(findmy::decodeNative(file, sizeof(file), decoded));
  assert(decoded.paired_at == initial.paired_at && decoded.index == 0);
  assert(!std::memcmp(decoded.public_point, initial.public_point, 57));
  assert(!std::memcmp(decoded.seed, initial.seed, 32));
  file[13] ^= 1;
  assert(!findmy::decodeNative(file, sizeof(file), decoded));
  assert(!findmy::decodeNative(file, sizeof(file) - 1, decoded));
  assert(findmy::encodeNative(initial, file));

  // Independent reference vectors from the scalar formula (u*d + v) mod n.
  // The production implementation uses only the equivalent public-point form.
  uint8_t point[28] = {};
  assert(findmy::advanceNative(decoded, initial.paired_at, point));
  assert(equalsHex(point, 28, "30de7af458fba6fd33be2dbd1130995cb6a8644db0cdc44eb0fcf2ee"));
  assert(findmy::advanceNative(decoded, initial.paired_at + 899, point));
  assert(decoded.index == 0);
  assert(findmy::advanceNative(decoded, initial.paired_at + 900, point));
  assert(decoded.index == 1);
  assert(equalsHex(point, 28, "6213e86f3f8b9ca9038396ecb8c7de0a61461da79752af4610d38950"));
  assert(findmy::advanceNative(decoded, initial.paired_at + 1800, point));
  assert(decoded.index == 2);
  assert(equalsHex(point, 28, "cf246b50c19a14e6604d2ea56240e047b0fc60ee837f062c75b0003b"));
  assert(findmy::advanceNative(decoded, initial.paired_at + 96 * 900, point));
  assert(decoded.index == 96);
  assert(equalsHex(point, 28, "333999ceebceb2d29ea0cc3022b6c21a61e4e927d191df51fb90b990"));
  auto saved = decoded;
  assert(!findmy::advanceNative(decoded, initial.paired_at + 95 * 900, point));
  assert(!std::memcmp(&saved, &decoded, sizeof(saved)));

  // A well-checksummed file containing an invalid point is still rejected.
  auto invalid = initial;
  std::memset(invalid.public_point, 0, sizeof(invalid.public_point));
  assert(findmy::encodeNative(invalid, file));
  assert(!findmy::decodeNative(file, sizeof(file), decoded));
  std::puts("Find My native key tests passed");
}
