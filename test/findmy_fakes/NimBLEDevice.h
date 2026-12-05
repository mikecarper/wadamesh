#pragma once
#include <cstdint>
#include <vector>
extern bool fake_ble_started, fake_ble_deinitialized, fake_fail_advertising;
extern std::vector<uint8_t> fake_advertisement, fake_address;
extern int fake_adv_own, fake_adv_min, fake_adv_max, fake_adv_conn, fake_adv_disc;
struct NimBLEDevice {
  static void init(const char*) { fake_ble_started = true; }
  static void deinit(bool) { fake_ble_deinitialized = true; }
};
enum { BLE_GAP_CONN_MODE_NON, BLE_GAP_DISC_MODE_NON, BLE_OWN_ADDR_RANDOM, BLE_HS_FOREVER };
struct ble_gap_adv_params { int conn_mode, disc_mode, itvl_min, itvl_max; };
inline int ble_hs_id_set_rnd(const uint8_t* p) { fake_address.assign(p, p + 6); return 0; }
inline int ble_gap_adv_set_data(const uint8_t* p, int n) { fake_advertisement.assign(p, p + n); return 0; }
inline int ble_gap_adv_start(int own, void*, int, const ble_gap_adv_params* p, void*, void*) {
  fake_adv_own = own; fake_adv_min = p->itvl_min; fake_adv_max = p->itvl_max;
  fake_adv_conn = p->conn_mode; fake_adv_disc = p->disc_mode;
  return fake_fail_advertising ? 1 : 0;
}
inline int ble_gap_adv_stop() { return 0; }
