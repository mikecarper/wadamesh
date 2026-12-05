#pragma once
#include <stdint.h>

extern bool fake_motion_available, fake_motion;
extern int fake_motion_checks, fake_motion_stops;

inline uint8_t pagerImuArmBeaconMotion() { return fake_motion_available ? 55 : 0; }
inline bool pagerImuPollBeaconMotion(uint8_t) {
  ++fake_motion_checks;
  const bool moved = fake_motion;
  fake_motion = false;
  return moved;
}
inline void pagerImuStopBeaconMotion(uint8_t) { ++fake_motion_stops; }
