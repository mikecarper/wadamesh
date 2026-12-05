// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

#include <stdint.h>

namespace pet_hike {

// KeymindCascade hike timing: either enrolled phone keeps the collar nearby.
class Presence {
public:
  enum class State { Off, Paused, Nearby, Waiting, Lost };

  State update(uint32_t now, bool enabled, bool available, uint8_t phones, uint16_t timeout) {
    if (!enabled || !available || phones) {
      _away = false;
      _state = !enabled ? State::Off : !available ? State::Paused : State::Nearby;
    } else {
      if (!_away) _since = now;
      _away = true;
      _state = uint32_t(now - _since) >= uint32_t(timeout) * 1000U ? State::Lost : State::Waiting;
    }
    return _state;
  }

  State state() const { return _state; }

private:
  uint32_t _since = 0;
  bool _away = false;
  State _state = State::Off;
};
}  // namespace pet_hike
