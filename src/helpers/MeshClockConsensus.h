#pragma once

#include <stdint.h>
#include <string.h>

// Based on KeymindCascade's rolling mesh clock consensus. WadaMesh selects
// the quorum by the presence of an operator-configured list of public keys.
class MeshClockConsensus {
public:
  static constexpr uint8_t Capacity = 16;
  static constexpr uint8_t KeySize = 32;
  static constexpr uint32_t SampleAgeMs = 2UL * 60 * 60 * 1000;
  static constexpr uint32_t AgreementSeconds = 600;
  static constexpr uint32_t RetryMs = 30UL * 60 * 1000;
  static constexpr uint64_t ResyncMs = 7ULL * 24 * 60 * 60 * 1000;

  struct Settings {
    uint32_t drift = 600;
    uint8_t enabled = 1;
    uint8_t edge = 1;
    uint8_t verifiedSamples = 3;
    uint8_t unverifiedSamples = 9;
    uint8_t keys[Capacity][KeySize] = {};

    int keySlot(const uint8_t* key) const {
      for (int i = 0; i < Capacity; ++i) {
        if (memcmp(keys[i], key, KeySize) == 0) return i;
      }
      return -1;
    }

    bool hasKey(const uint8_t* key) const {
      const uint8_t empty[KeySize] = {};
      return memcmp(key, empty, KeySize) != 0 && keySlot(key) >= 0;
    }

    uint8_t keyCount() const {
      uint8_t count = 0;
      const uint8_t empty[KeySize] = {};
      for (const auto& key : keys) {
        if (memcmp(key, empty, KeySize) != 0) ++count;
      }
      return count;
    }

    bool valid() const {
      return enabled <= 1 && edge <= 1 && drift >= 30 && drift <= 86400
          && verifiedSamples >= 1 && verifiedSamples < unverifiedSamples
          && unverifiedSamples >= 3 && unverifiedSamples <= Capacity;
    }
  };

  struct Estimate {
    uint32_t epoch = 0;
    uint8_t fresh = 0;
    uint8_t agreeing = 0;
    uint8_t required = 0;
    bool ready() const { return agreeing >= required && required != 0; }
  };

  void begin(uint32_t now, const Settings& settings) {
    _lastMillis = now;
    configure(settings);
  }

  void configure(const Settings& settings) {
    _settings = settings;
    _verifiedOnly = settings.keyCount() != 0;
    for (auto& sample : _samples) sample = {};
    _waitingForQuorum = true;
    _nextAttempt = _uptime < RetryMs ? RetryMs : _uptime;
  }

  const Settings& settings() const { return _settings; }
  bool verifiedOnly() const { return _verifiedOnly; }
  bool accepts(bool verified) const { return collecting() && (!_verifiedOnly || verified); }

  void tick(uint32_t now) {
    _uptime += uint32_t(now - _lastMillis);
    _lastMillis = now;
  }

  bool collecting() const {
    return _settings.enabled && _nextAttempt <= _uptime + SampleAgeMs;
  }

  void observe(bool advert, bool verified, uint64_t source, uint64_t path, uint32_t sent,
               uint32_t transit, uint32_t minimum, uint32_t maximum) {
    if (!accepts(verified) || sent < minimum || sent > maximum || transit > maximum - sent) return;

    Sample* same = nullptr;
    Sample* oldest = &_samples[0];
    for (auto& sample : _samples) {
      if (sample.sent && sample.source == source && sample.advert == advert) same = &sample;
      if (!sample.sent || (oldest->sent && sample.received < oldest->received)) oldest = &sample;
    }
    // A repeated or older advert must not refresh the age of its timestamp.
    if (same && sent <= same->sent) return;
    if (!_settings.edge) {
      for (const auto& sample : _samples) {
        if (&sample != same && fresh(sample) && sample.path == path) return;
      }
    }
    Sample& slot = same ? *same : *oldest;
    slot = {source, path, _uptime, sent, transit, advert};
    if (_waitingForQuorum && estimate(maximum).ready()) request();
  }

  Estimate estimate(uint32_t maximum) const {
    Estimate result;
    result.required = _verifiedOnly ? _settings.verifiedSamples : _settings.unverifiedSamples;
    uint32_t values[Capacity];
    for (const auto& sample : _samples) {
      if (!fresh(sample)) continue;
      const uint32_t epoch = sample.sent + sample.transit;
      const uint32_t age = (_uptime - sample.received) / 1000;
      if (epoch > maximum || age > maximum - epoch) continue;
      uint8_t i = result.fresh++;
      const uint32_t current = epoch + age;
      while (i > 0 && values[i - 1] > current) {
        values[i] = values[i - 1];
        --i;
      }
      values[i] = current;
    }

    if (result.fresh == 0) return result;
    const uint8_t majority = result.fresh / 2 + 1;
    if (majority > result.required) result.required = majority;
    result.epoch = values[result.fresh / 2];
    for (uint8_t i = 0; i < result.fresh; ++i) {
      const uint32_t value = values[i];
      const uint32_t difference = value > result.epoch ? value - result.epoch : result.epoch - value;
      if (difference <= AgreementSeconds) ++result.agreeing;
    }
    return result;
  }

  bool due() const { return _settings.enabled && _uptime >= _nextAttempt; }
  void request() { _nextAttempt = _uptime; }
  void finish(bool success) {
    _waitingForQuorum = !success;
    _nextAttempt = _uptime + (success ? ResyncMs : RetryMs);
  }

private:
  struct Sample {
    uint64_t source;
    uint64_t path;
    uint64_t received;
    uint32_t sent;
    uint32_t transit;
    bool advert;
  };

  bool fresh(const Sample& sample) const {
    return sample.sent != 0 && _uptime - sample.received <= SampleAgeMs;
  }

  Settings _settings;
  Sample _samples[Capacity] = {};
  uint64_t _uptime = 0;
  uint64_t _nextAttempt = RetryMs;
  uint32_t _lastMillis = 0;
  bool _verifiedOnly = false;
  bool _waitingForQuorum = true;
};
