// SPDX-License-Identifier: GPL-3.0-or-later
#include "FindMyNative.h"

#if WADA_FINDMY_BEACON
#include "../FindMyBeaconCodec.h"
#include <mbedtls/bignum.h>
#include <mbedtls/ecp.h>
#include <mbedtls/platform_util.h>
#include <mbedtls/sha256.h>
#include <string.h>

// The experimental Find My key schedule is documented by FindMy.py and
// ESP32 Find My (see FIND_MY.md). This implementation calculates u*P + v*G
// from the public master point, without storing the private master scalar.
namespace findmy {
namespace {
constexpr size_t kChecksumOffset = kNativeFileSize - 8;

uint32_t readU32(const uint8_t* p) {
  return ((uint32_t)p[0] << 24) | ((uint32_t)p[1] << 16) |
         ((uint32_t)p[2] << 8) | p[3];
}
void writeU32(uint8_t* p, uint32_t value) {
  p[0] = (uint8_t)(value >> 24); p[1] = (uint8_t)(value >> 16);
  p[2] = (uint8_t)(value >> 8);  p[3] = (uint8_t)value;
}

bool digest(const uint8_t* data, size_t size, uint8_t out[32]) {
  return mbedtls_sha256_ret(data, size, out, 0) == 0;
}

bool kdf(const uint8_t seed[32], const char* label, uint8_t* out, size_t size) {
  uint32_t counter = 1;
  while (size) {
    uint8_t block[32], number[4];
    writeU32(number, counter++);
    mbedtls_sha256_context ctx;
    mbedtls_sha256_init(&ctx);
    int rc = mbedtls_sha256_starts_ret(&ctx, 0);
    if (!rc) rc = mbedtls_sha256_update_ret(&ctx, seed, 32);
    if (!rc) rc = mbedtls_sha256_update_ret(&ctx, number, sizeof(number));
    if (!rc) rc = mbedtls_sha256_update_ret(&ctx, (const uint8_t*)label, strlen(label));
    if (!rc) rc = mbedtls_sha256_finish_ret(&ctx, block);
    mbedtls_sha256_free(&ctx);
    if (rc) { mbedtls_platform_zeroize(block, sizeof(block)); return false; }
    const size_t n = size < sizeof(block) ? size : sizeof(block);
    memcpy(out, block, n);
    mbedtls_platform_zeroize(block, sizeof(block));
    out += n;
    size -= n;
  }
  return true;
}

bool validPoint(const uint8_t point[57]) {
  mbedtls_ecp_group group;
  mbedtls_ecp_point master;
  mbedtls_ecp_group_init(&group);
  mbedtls_ecp_point_init(&master);
  int rc = mbedtls_ecp_group_load(&group, MBEDTLS_ECP_DP_SECP224R1);
  if (!rc) rc = mbedtls_ecp_point_read_binary(&group, &master, point, 57);
  if (!rc) rc = mbedtls_ecp_check_pubkey(&group, &master);
  mbedtls_ecp_point_free(&master);
  mbedtls_ecp_group_free(&group);
  return rc == 0;
}

bool publicForSeed(const NativeKey& key, uint8_t out[28]) {
  uint8_t diversified[72];
  if (!kdf(key.seed, "diversify", diversified, sizeof(diversified))) return false;
  mbedtls_ecp_group group;
  mbedtls_ecp_point master, result;
  mbedtls_mpi u, v, order_minus_one;
  mbedtls_ecp_group_init(&group);
  mbedtls_ecp_point_init(&master); mbedtls_ecp_point_init(&result);
  mbedtls_mpi_init(&u); mbedtls_mpi_init(&v); mbedtls_mpi_init(&order_minus_one);
  int rc = mbedtls_ecp_group_load(&group, MBEDTLS_ECP_DP_SECP224R1);
  if (!rc) rc = mbedtls_ecp_point_read_binary(&group, &master, key.public_point, 57);
  if (!rc) rc = mbedtls_ecp_check_pubkey(&group, &master);
  if (!rc) rc = mbedtls_mpi_sub_int(&order_minus_one, &group.N, 1);
  if (!rc) rc = mbedtls_mpi_read_binary(&u, diversified, 36);
  if (!rc) rc = mbedtls_mpi_mod_mpi(&u, &u, &order_minus_one);
  if (!rc) rc = mbedtls_mpi_add_int(&u, &u, 1);
  if (!rc) rc = mbedtls_mpi_read_binary(&v, diversified + 36, 36);
  if (!rc) rc = mbedtls_mpi_mod_mpi(&v, &v, &order_minus_one);
  if (!rc) rc = mbedtls_mpi_add_int(&v, &v, 1);
  if (!rc) rc = mbedtls_ecp_muladd(&group, &result, &u, &master, &v, &group.G);
  if (!rc) rc = mbedtls_ecp_check_pubkey(&group, &result);
  if (!rc) rc = mbedtls_mpi_write_binary(&result.X, out, 28);
  mbedtls_mpi_free(&u); mbedtls_mpi_free(&v); mbedtls_mpi_free(&order_minus_one);
  mbedtls_ecp_point_free(&master); mbedtls_ecp_point_free(&result);
  mbedtls_ecp_group_free(&group);
  mbedtls_platform_zeroize(diversified, sizeof(diversified));
  return rc == 0 && validKey(out);
}
}  // namespace

bool decodeNative(const uint8_t* data, size_t size, NativeKey& out) {
  if (!data || size != kNativeFileSize || memcmp(data, "WFM1", 4) != 0) return false;
  uint8_t hash[32];
  if (!digest(data, kChecksumOffset, hash) || memcmp(data + kChecksumOffset, hash, 8) != 0)
    return false;
  NativeKey key = {};
  key.paired_at = readU32(data + 4);
  key.index = readU32(data + 8);
  memcpy(key.public_point, data + 12, sizeof(key.public_point));
  memcpy(key.seed, data + 69, sizeof(key.seed));
  bool seed_nonzero = false;
  for (uint8_t byte : key.seed) seed_nonzero |= byte != 0;
  // Times before 2020 are not supported by this registration format.
  const bool ok = key.paired_at >= 1577836800UL && seed_nonzero && validPoint(key.public_point);
  if (ok) out = key;
  mbedtls_platform_zeroize(&key, sizeof(key));
  return ok;
}

bool encodeNative(const NativeKey& key, uint8_t out[kNativeFileSize]) {
  if (!out) return false;
  memcpy(out, "WFM1", 4);
  writeU32(out + 4, key.paired_at);
  writeU32(out + 8, key.index);
  memcpy(out + 12, key.public_point, sizeof(key.public_point));
  memcpy(out + 69, key.seed, sizeof(key.seed));
  uint8_t hash[32];
  if (!digest(out, kChecksumOffset, hash)) return false;
  memcpy(out + kChecksumOffset, hash, 8);
  return true;
}

bool nativeIndexAt(const NativeKey& key, uint32_t now, uint32_t& index) {
  if (now < key.paired_at) return false;
  index = (now - key.paired_at) / kNativePeriodSeconds;
  return index >= key.index;
}

bool advanceNative(NativeKey& key, uint32_t now, uint8_t public_x[28], void (*yield_fn)()) {
  uint32_t target;
  if (!public_x || !nativeIndexAt(key, now, target)) return false;
  NativeKey next = key;
  while (next.index < target) {
    uint8_t seed[32];
    if (!kdf(next.seed, "update", seed, sizeof(seed))) {
      mbedtls_platform_zeroize(&next, sizeof(next));
      return false;
    }
    memcpy(next.seed, seed, sizeof(seed));
    mbedtls_platform_zeroize(seed, sizeof(seed));
    ++next.index;
    if (yield_fn && (next.index & 127u) == 0) yield_fn();
  }
  uint8_t candidate[28];
  const bool ok = publicForSeed(next, candidate);
  if (ok) { key = next; memcpy(public_x, candidate, sizeof(candidate)); }
  mbedtls_platform_zeroize(&next, sizeof(next));
  return ok;
}
}  // namespace findmy
#endif
