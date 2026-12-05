#pragma once

#include "helpers/MeshClockConsensus.h"

class ClockFloorRTC;

class MeshClockSync {
public:
  void begin(ClockFloorRTC& rtc);
  void loop();
  bool enabled() const { return _consensus.settings().enabled; }
  bool edge() const { return _consensus.settings().edge; }
  bool collecting() const;
  bool publicAllowed() const { return collecting() && !_consensus.verifiedOnly(); }
  bool setEnabled(bool enabled);
  const char* request();
  bool runCli(const char* command, char* reply, size_t cap);

  void observeAdvert(const uint8_t* key, uint64_t path, uint32_t sent, uint32_t transit);
  void observePublic(const uint8_t* text, size_t len, uint64_t path, uint32_t sent, uint32_t transit);

private:
  using Settings = MeshClockConsensus::Settings;
  bool save(const Settings& settings);
  void status(char* reply, size_t cap) const;
  void observe(bool advert, bool verified, const uint8_t* identity, size_t len,
               uint64_t path, uint32_t sent, uint32_t transit);

  MeshClockConsensus _consensus;
  ClockFloorRTC* _rtc = nullptr;
  uint32_t _minimum = 0;
  const char* _result = "waiting";
};
