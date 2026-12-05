#if defined(ESP32)

#include "MeshClockSync.h"
#include "SdNvsPrefs.h"
#include "helpers/ClockFloorRTC.h"

#include <Arduino.h>
#include <RTClib.h>
#include <Utils.h>

namespace {
constexpr char kNamespace[] = "mesh-clock";
constexpr char kSettings[] = "settings-v1";
constexpr uint32_t kMaxEpoch = ClockFloorRTC::MAX_PLAUSIBLE_EPOCH;

bool parseNumber(const char* str, uint32_t limit, uint32_t& value) {
  value = 0;
  if (!*str) return false;
  for (; *str; ++str) {
    if (*str < '0' || *str > '9') return false;
    value = value * 10 + (*str - '0');
    if (value > limit) return false;
  }
  return true;
}

int hexDigit(char c) {
  if (c >= '0' && c <= '9') return c - '0';
  if (c >= 'a' && c <= 'f') return c - 'a' + 10;
  if (c >= 'A' && c <= 'F') return c - 'A' + 10;
  return -1;
}

bool parseKey(const char* str, uint8_t* key) {
  if (strlen(str) != MeshClockConsensus::KeySize * 2) return false;
  bool nonzero = false;
  for (size_t i = 0; i < MeshClockConsensus::KeySize; ++i) {
    const int high = hexDigit(str[2 * i]);
    const int low = hexDigit(str[2 * i + 1]);
    if (high < 0 || low < 0) return false;
    key[i] = (high << 4) | low;
    nonzero |= key[i] != 0;
  }
  return nonzero;
}
}  // namespace

void MeshClockSync::begin(ClockFloorRTC& rtc) {
  _rtc = &rtc;
  const uint32_t built = DateTime(__DATE__, __TIME__).unixtime();
  _minimum = max(built, ClockFloorRTC::MIN_VALID_EPOCH + 1);
  Settings settings;
  SdNvsPrefs prefs;
  if (prefs.begin(kNamespace, true)) {
    if (prefs.getBytes(kSettings, &settings, sizeof(settings)) != sizeof(settings) || !settings.valid()) {
      settings = Settings{};
    }
  }
  prefs.end();
  _consensus.begin(millis(), settings);
}

bool MeshClockSync::save(const Settings& settings) {
  if (!settings.valid()) return false;
  SdNvsPrefs prefs;
  if (!prefs.begin(kNamespace)) return false;
  const bool saved = prefs.putBytes(kSettings, &settings, sizeof(settings)) == sizeof(settings);
  prefs.end();
  if (!saved) return false;
  _consensus.tick(millis());
  _consensus.configure(settings);
  _result = "waiting";
  return true;
}

bool MeshClockSync::setEnabled(bool enabled) {
  Settings settings = _consensus.settings();
  if (enabled == bool(settings.enabled)) return true;
  settings.enabled = enabled;
  return save(settings);
}

bool MeshClockSync::collecting() const {
  return _rtc && _rtc->source() != ClockFloorRTC::ClockSource::ExternalSync && _consensus.collecting();
}

const char* MeshClockSync::request() {
  if (!enabled()) return "Mesh clock sync is off";
  if (_rtc->source() == ClockFloorRTC::ClockSource::ExternalSync) return "Clock is already set by an external source";
  _consensus.tick(millis());
  _consensus.request();
  return "Mesh clock sync queued";
}

void MeshClockSync::loop() {
  _consensus.tick(millis());
  if (!collecting() || !_consensus.due()) return;
  const auto estimate = _consensus.estimate(kMaxEpoch);
  if (!estimate.ready()) {
    _result = estimate.fresh < estimate.required ? "waiting for samples" : "no consensus";
    _consensus.finish(false);
    return;
  }

  const uint32_t old = _rtc->getCurrentTime();
  const uint32_t delta = old > estimate.epoch ? old - estimate.epoch : estimate.epoch - old;
  if (_rtc->timeIsCurrent() && delta <= _consensus.settings().drift) {
    _result = "within drift";
  } else if (_rtc->setMeshConsensusTime(estimate.epoch)) {
    _result = old > estimate.epoch ? "corrected backward" : "corrected forward";
  } else {
    _result = "estimate rejected";
    _consensus.finish(false);
    return;
  }
  _consensus.finish(true);
}

void MeshClockSync::observe(bool advert, bool verified, const uint8_t* identity, size_t len,
                            uint64_t path, uint32_t sent, uint32_t transit) {
  _consensus.tick(millis());
  uint64_t source = 0;
  mesh::Utils::sha256(reinterpret_cast<uint8_t*>(&source), sizeof(source), identity, len);
  _consensus.observe(advert, verified, source, path, sent, transit, _minimum, kMaxEpoch);
}

void MeshClockSync::observeAdvert(const uint8_t* key, uint64_t path, uint32_t sent, uint32_t transit) {
  if (!collecting()) return;
  const bool verified = _consensus.verifiedOnly() && _consensus.settings().hasKey(key);
  if (_consensus.accepts(verified)) {
    observe(true, verified, key, MeshClockConsensus::KeySize, path, sent, transit);
  }
}

void MeshClockSync::observePublic(const uint8_t* text, size_t len, uint64_t path, uint32_t sent, uint32_t transit) {
  if (!publicAllowed()) return;
  const auto* colon = static_cast<const uint8_t*>(memchr(text, ':', len));
  if (!colon) return;
  size_t nameLen = colon - text;
  while (nameLen && text[nameLen - 1] == ' ') --nameLen;
  uint8_t name[31];
  if (nameLen == 0 || nameLen > sizeof(name)) return;
  for (size_t i = 0; i < nameLen; ++i) {
    uint8_t c = text[i];
    if (c < 0x20) return;
    name[i] = c >= 'A' && c <= 'Z' ? c + ('a' - 'A') : c;
  }
  observe(false, false, name, nameLen, path, sent, transit);
}

void MeshClockSync::status(char* reply, size_t cap) const {
  const auto estimate = _consensus.estimate(kMaxEpoch);
  const char* state = _result;
  if (!enabled()) state = "off";
  else if (_rtc->source() == ClockFloorRTC::ClockSource::ExternalSync) state = "external clock";
  snprintf(reply, cap, "> %s | %s %u/%u agree (%u fresh) | %u keys | %s",
           state, _consensus.verifiedOnly() ? "verified" : "unverified",
           estimate.agreeing, estimate.required, estimate.fresh, _consensus.settings().keyCount(),
           edge() ? "edge" : "paths");
}

bool MeshClockSync::runCli(const char* command, char* reply, size_t cap) {
  const Settings& current = _consensus.settings();
  if (strcmp(command, "get clock.sync") == 0 || strcmp(command, "get clock.sync.status") == 0) {
    status(reply, cap);
    return true;
  }
  if (strcmp(command, "clock.sync.mesh now") == 0) {
    snprintf(reply, cap, "%s", request());
    return true;
  }
  if (strncmp(command, "get clock.sync.", 15) == 0) {
    const char* field = command + 15;
    if (strcmp(field, "mesh") == 0) snprintf(reply, cap, "> %s", enabled() ? "on" : "off");
    else if (strcmp(field, "mesh.edge") == 0) snprintf(reply, cap, "> %s", edge() ? "on" : "off");
    else if (strcmp(field, "drift") == 0) snprintf(reply, cap, "> %lu", (unsigned long)current.drift);
    else if (strcmp(field, "samples") == 0) snprintf(reply, cap, "> %u", current.unverifiedSamples);
    else if (strcmp(field, "verified.samples") == 0) snprintf(reply, cap, "> %u", current.verifiedSamples);
    else if (strcmp(field, "trusted") == 0) {
      snprintf(reply, cap, "> %u keys. Use get clock.sync.trusted <1-%u>", current.keyCount(), MeshClockConsensus::Capacity);
    } else if (strncmp(field, "trusted ", 8) == 0) {
      uint32_t slot = 0;
      if (!parseNumber(field + 8, MeshClockConsensus::Capacity, slot) || slot == 0) {
        snprintf(reply, cap, "Err - invalid key slot");
      } else {
        const uint8_t empty[MeshClockConsensus::KeySize] = {};
        char hex[2 * sizeof(empty) + 1];
        mesh::Utils::toHex(hex, current.keys[slot - 1], sizeof(empty));
        snprintf(reply, cap, "> %lu %s", (unsigned long)slot,
                 memcmp(empty, current.keys[slot - 1], sizeof(empty)) == 0 ? "empty" : hex);
      }
    } else return false;
    return true;
  }
  if (strncmp(command, "set clock.sync.", 15) != 0) return false;
  Settings settings = current;
  const char* field = command + 15;
  const char* separator = strchr(field, ' ');
  if (!separator) return false;
  const size_t nameLen = separator - field;
  const char* value = separator + 1;
  auto isField = [field, nameLen](const char* name) {
    return strlen(name) == nameLen && memcmp(name, field, nameLen) == 0;
  };

  bool valid = true;
  uint32_t number = 0;
  if (isField("mesh") || isField("mesh.edge")) {
    valid = strcmp(value, "on") == 0 || strcmp(value, "off") == 0;
    (isField("mesh") ? settings.enabled : settings.edge) = strcmp(value, "on") == 0;
  } else if (isField("samples") || isField("verified.samples")) {
    valid = parseNumber(value, MeshClockConsensus::Capacity, number);
    (isField("samples") ? settings.unverifiedSamples : settings.verifiedSamples) = number;
  } else if (isField("drift")) {
    valid = parseNumber(value, 86400, settings.drift);
  } else if (isField("trusted")) {
    const bool add = strncmp(value, "add ", 4) == 0;
    const bool remove = strncmp(value, "remove ", 7) == 0;
    uint8_t key[MeshClockConsensus::KeySize];
    valid = (add || remove) && parseKey(value + (add ? 4 : 7), key);
    if (valid) {
      const uint8_t empty[sizeof(key)] = {};
      int slot = settings.keySlot(key);
      if (add && slot < 0) slot = settings.keySlot(empty);
      valid = slot >= 0;
      if (valid) memcpy(settings.keys[slot], add ? key : empty, sizeof(key));
    }
  } else return false;

  const char* message = "OK";
  if (!valid || !settings.valid()) message = "Err - invalid clock sync setting or key";
  else if (!save(settings)) message = "Err - unable to save clock sync settings";
  snprintf(reply, cap, "%s", message);
  return true;
}

#endif
