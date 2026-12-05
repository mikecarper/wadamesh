// SPDX-License-Identifier: GPL-3.0-or-later
// ESP32 port of KeymindCascade's RAK native_pings/hike.c service and enrollment.
#include "PetHike.h"

#if WADA_PET_HIKE
#include "SdNvsPrefs.h"
#include "helpers/PetHikeState.h"
#include <NimBLEDevice.h>
#include <atomic>
#include <esp_system.h>

namespace pet_hike {
namespace {
constexpr char kService[] = "caa50001-a471-47ba-898a-f85af2612101";
constexpr char kClaim[] = "caa50002-a471-47ba-898a-f85af2612101";
constexpr char kNamespace[] = "pet-hike";
constexpr char kSettingsKey[] = "config-v1";
constexpr uint8_t kEmpty = 0xff;
constexpr uint8_t kKeySize = 32;

struct Phone {
  uint8_t type = kEmpty;
  uint8_t address[6] = {};
};

struct Settings {
  Phone phones[2];
  uint8_t owner[kKeySize] = {};
  uint16_t timeout = 180;
  uint8_t enabled = 0;
};

Settings settings;
Presence presence;
NimBLEServer* server = nullptr;
bool running = false;
bool advertising_failed = false;
uint8_t present = 0;
uint32_t last_poll = 0;
uint32_t enrollment_start = 0;
uint8_t attempts = 0;
uint8_t enrollment_slot = 0;
std::atomic<uint32_t> passkey{0};

// The host callback queues a claim. The main loop owns enrollment and storage.
struct Claim {
  ble_addr_t identity;
  uint32_t code;
  bool ready;
};
Claim pending = {};
portMUX_TYPE claim_lock = portMUX_INITIALIZER_UNLOCKED;
constexpr uint16_t kNoConnection = BLE_HS_CONN_HANDLE_NONE;
uint16_t connections[CONFIG_BT_NIMBLE_MAX_CONNECTIONS];

bool filled(size_t i) { return settings.phones[i].type != kEmpty; }
bool enrolling() { return attempts && uint32_t(millis() - enrollment_start) < 120000U; }

void closeEnrollment() {
  attempts = 0;
  const uint32_t pin = esp_random() % 1000000U;
  passkey.store(pin);
  if (server) NimBLEDevice::setSecurityPasskey(pin);
}

void snapshotConnections(uint16_t (&handles)[CONFIG_BT_NIMBLE_MAX_CONNECTIONS]) {
  portENTER_CRITICAL(&claim_lock);
  memcpy(handles, connections, sizeof(handles));
  portEXIT_CRITICAL(&claim_lock);
}

int phoneSlot(const ble_addr_t& identity) {
  for (int i = 0; i < 2; ++i) {
    if (settings.phones[i].type == (identity.type & 1U)
        && memcmp(settings.phones[i].address, identity.val, sizeof(identity.val)) == 0) return i;
  }
  return -1;
}

bool save(const Settings& next) {
  SdNvsPrefs prefs;
  if (!prefs.begin(kNamespace)) return false;
  const bool ok = prefs.putBytes(kSettingsKey, &next, sizeof(next)) == sizeof(next);
  prefs.end();
  if (ok) settings = next;
  return ok;
}

bool number(const char* text, uint32_t max, uint32_t& value) {
  value = 0;
  if (!*text) return false;
  while (*text) {
    const char c = *text++;
    if (c < '0' || c > '9') return false;
    value = value * 10U + (c - '0');
    if (value > max) return false;
  }
  return true;
}

bool parseKey(const char* text, uint8_t* key) {
  if (strlen(text) != kKeySize * 2) return false;
  for (unsigned i = 0; i < kKeySize; ++i) {
    uint8_t value = 0;
    for (unsigned digit = 0; digit < 2; ++digit) {
      const char c = text[2 * i + digit];
      if (c >= '0' && c <= '9') value = value * 16U + (c - '0');
      else if (c >= 'a' && c <= 'f') value = value * 16U + (c - 'a' + 10);
      else if (c >= 'A' && c <= 'F') value = value * 16U + (c - 'A' + 10);
      else return false;
    }
    key[i] = value;
  }
  const uint8_t empty[kKeySize] = {};
  return memcmp(key, empty, sizeof(empty)) != 0;
}

class ClaimCallbacks final : public NimBLECharacteristicCallbacks {
  void onWrite(NimBLECharacteristic* characteristic, ble_gap_conn_desc* peer) override {
    if (!peer || !peer->sec_state.encrypted || !peer->sec_state.bonded) return;
    const auto value = characteristic->getValue();
    uint32_t code;
    if (value.length() != 6 || !number(value.c_str(), 999999, code)
        || strlen(value.c_str()) != 6) return;
    portENTER_CRITICAL(&claim_lock);
    if (!pending.ready) pending = {peer->peer_id_addr, code, true};
    portEXIT_CRITICAL(&claim_lock);
  }
};

class ServerCallbacks final : public NimBLEServerCallbacks {
  uint32_t onPassKeyRequest() override { return passkey.load(); }
  void onConnect(NimBLEServer*, ble_gap_conn_desc* peer) override {
    if (!peer) return;
    portENTER_CRITICAL(&claim_lock);
    for (auto& handle : connections) {
      if (handle != kNoConnection) continue;
      handle = peer->conn_handle;
      break;
    }
    portEXIT_CRITICAL(&claim_lock);
  }
  void onDisconnect(NimBLEServer*, ble_gap_conn_desc* peer) override {
    if (!peer) return;
    portENTER_CRITICAL(&claim_lock);
    for (auto& handle : connections) {
      if (handle == peer->conn_handle) handle = kNoConnection;
    }
    portEXIT_CRITICAL(&claim_lock);
  }
};

ClaimCallbacks claim_callbacks;
ServerCallbacks server_callbacks;

const char* stateName() {
  switch (presence.state()) {
    case Presence::State::Off: return "off";
    case Presence::State::Paused: return "paused";
    case Presence::State::Nearby: return "nearby";
    case Presence::State::Waiting: return "waiting";
    case Presence::State::Lost: return "lost";
  }
  return "off";
}

void processClaim() {
  portENTER_CRITICAL(&claim_lock);
  const Claim claim = pending;
  pending.ready = false;
  portEXIT_CRITICAL(&claim_lock);
  if (!claim.ready || !enrolling() || !running || phoneSlot(claim.identity) >= 0) return;
  if (claim.code != passkey.load()) {
    if (--attempts == 0) closeEnrollment();
    return;
  }
  Settings next = settings;
  Phone& phone = next.phones[enrollment_slot];
  phone.type = claim.identity.type & 1U;
  memcpy(phone.address, claim.identity.val, sizeof(phone.address));
  if (save(next)) closeEnrollment();
}
}  // namespace

void load() {
  closeEnrollment();
  SdNvsPrefs prefs;
  if (!prefs.begin(kNamespace, true)) return;
  Settings stored;
  if (prefs.getBytes(kSettingsKey, &stored, sizeof(stored)) == sizeof(stored)
      && stored.timeout >= 1 && stored.timeout <= 3600 && stored.enabled <= 1
      && (stored.phones[0].type <= 1 || stored.phones[0].type == kEmpty)
      && (stored.phones[1].type <= 1 || stored.phones[1].type == kEmpty)) settings = stored;
  prefs.end();
}

bool wantsBle() { return settings.enabled || enrolling(); }
bool ownsBle() { return server != nullptr; }
bool lost() { return presence.state() == Presence::State::Lost; }

bool ownerKey(uint8_t* key) {
  const uint8_t empty[kKeySize] = {};
  if (memcmp(settings.owner, empty, sizeof(empty)) == 0) return false;
  memcpy(key, settings.owner, sizeof(settings.owner));
  return true;
}

void beginBle() {
  for (auto& handle : connections) handle = kNoConnection;
  NimBLEDevice::init("Pet Collar");
  NimBLEDevice::setSecurityAuth(true, true, true);
  NimBLEDevice::setSecurityIOCap(BLE_HS_IO_DISPLAY_ONLY);
  NimBLEDevice::setSecurityPasskey(passkey.load());
  server = NimBLEDevice::createServer();
  server->setCallbacks(&server_callbacks, false);
  server->advertiseOnDisconnect(false);
  auto* service = server->createService(kService);
  auto* claim = service->createCharacteristic(kClaim, NIMBLE_PROPERTY::WRITE | NIMBLE_PROPERTY::WRITE_ENC, 6);
  claim->setCallbacks(&claim_callbacks);
  service->start();
  auto* advertising = NimBLEDevice::getAdvertising();
  advertising->addServiceUUID(kService);
  advertising->setName("Pet Collar");
  advertising->setScanResponse(true);
  advertising->setMinInterval(320);
  advertising->setMaxInterval(400);
}

void setBleRunning(bool enabled) {
  if (!server) return;
  running = enabled;
  if (running) return;
  NimBLEDevice::getAdvertising()->stop();
  uint16_t handles[CONFIG_BT_NIMBLE_MAX_CONNECTIONS];
  snapshotConnections(handles);
  for (auto handle : handles) {
    if (handle != kNoConnection) server->disconnect(handle);
  }
  present = 0;
  presence.update(millis(), settings.enabled, false, 0, settings.timeout);
}

void stackGoingDown() {
  setBleRunning(false);
  server = nullptr;
  portENTER_CRITICAL(&claim_lock);
  pending.ready = false;
  portEXIT_CRITICAL(&claim_lock);
}

void loop() {
  const uint32_t now = millis();
  if (attempts && !enrolling()) closeEnrollment();
  if (!running || !server) {
    presence.update(now, settings.enabled, false, 0, settings.timeout);
    return;
  }
  processClaim();
  if (uint32_t(now - last_poll) < 500) return;
  last_poll = now;
  const bool enrolling_now = enrolling();
  present = 0;
  uint16_t handles[CONFIG_BT_NIMBLE_MAX_CONNECTIONS];
  snapshotConnections(handles);
  for (auto handle : handles) {
    ble_gap_conn_desc peer;
    if (handle == kNoConnection || ble_gap_conn_find(handle, &peer) != 0) continue;
    const int slot = phoneSlot(peer.peer_id_addr);
    if (slot < 0 && !enrolling_now) server->disconnect(handle);
    else if (!peer.sec_state.encrypted) NimBLEDevice::startSecurity(handle);
    else if (slot >= 0 && peer.sec_state.bonded) present |= 1U << slot;
  }
  const uint8_t enrolled = (filled(0) ? 1 : 0) | (filled(1) ? 2 : 0);
  const bool should_advertise = enrolling_now || (settings.enabled && present != enrolled);
  auto* advertising = NimBLEDevice::getAdvertising();
  advertising_failed = false;
  if (should_advertise && !advertising->isAdvertising()) advertising_failed = !advertising->start();
  else if (!should_advertise && advertising->isAdvertising()) advertising->stop();
  presence.update(now, settings.enabled, !advertising_failed || present, present, settings.timeout);
}

bool runCli(const char* command, char* reply, size_t cap, bool bluetooth_enabled) {
  if (strncmp(command, "pet ", 4) != 0) return false;
  const char* arg = command + 4;
  if (strcmp(arg, "hike") == 0 || strcmp(arg, "status") == 0) {
    uint8_t owner[kKeySize];
    snprintf(reply, cap, "> hike=%s timeout_s=%u state=%s owner=%s%s", settings.enabled ? "on" : "off",
             unsigned(settings.timeout), stateName(), ownerKey(owner) ? "set" : "unset",
             advertising_failed ? " BLE advertising failed" : "");
    return true;
  }
  if (strcmp(arg, "phones") == 0) {
    auto status = [](int i) { return !filled(i) ? "empty" : present & (1U << i) ? "connected" : "away"; };
    snprintf(reply, cap, "> phone1=%s phone2=%s", status(0), status(1));
    return true;
  }

  Settings next = settings;
  const char* error = nullptr;
  if (strcmp(arg, "hike on") == 0 || strcmp(arg, "hike off") == 0) {
    next.enabled = strcmp(arg, "hike on") == 0;
    if (next.enabled && !bluetooth_enabled) error = "Err - turn Bluetooth on first";
    else if (next.enabled && !filled(0) && !filled(1)) error = "Err - enroll an owner phone first";
  } else if (strncmp(arg, "hike timeout ", 13) == 0) {
    uint32_t seconds;
    if (!number(arg + 13, 3600, seconds) || seconds == 0) error = "Err - timeout must be 1-3600 seconds";
    else next.timeout = seconds;
  } else if (strncmp(arg, "owner ", 6) == 0) {
    if (strcmp(arg + 6, "off") == 0) memset(next.owner, 0, sizeof(next.owner));
    else if (!parseKey(arg + 6, next.owner)) error = "Err - enter the owner's full contact key";
  } else if (strncmp(arg, "phone ", 6) == 0 && (arg[6] == '1' || arg[6] == '2') && arg[7] == ' ') {
    const uint8_t i = arg[6] - '1';
    if (strcmp(arg + 8, "enroll") == 0) {
      if (!bluetooth_enabled) error = "Err - turn Bluetooth on first";
      else if (filled(i)) error = "Err - that phone slot is occupied";
      else {
        enrollment_slot = i;
        const uint32_t code = esp_random() % 1000000U;
        passkey.store(code);
        if (ownsBle()) NimBLEDevice::setSecurityPasskey(code);
        enrollment_start = millis();
        attempts = 5;
        snprintf(reply, cap, "> phone=%u code=%06lu expires_s=120", unsigned(i + 1), (unsigned long)code);
        return true;
      }
    } else if (strcmp(arg + 8, "forget") == 0) {
      next.phones[i] = {};
      if (!filled(1 - i)) next.enabled = 0;
      if (save(next)) closeEnrollment();
      else error = "Err - could not save phone settings";
      snprintf(reply, cap, "%s", error ? error : "OK");
      return true;
    } else error = "Err - use pet phone <1|2> <enroll|forget>";
  } else return false;

  if (!error && !save(next)) error = "Err - could not save pet settings";
  snprintf(reply, cap, "%s", error ? error : "OK");
  return true;
}
}  // namespace pet_hike
#endif
