// SPDX-License-Identifier: GPL-3.0-or-later
#include "helpers/PetHikeState.h"
#include "helpers/TrackerProtocol.h"
#include <assert.h>

int main() {
  using pet_hike::Presence;
  using State = Presence::State;
  Presence collar;
  assert(collar.update(0, false, true, 0, 180) == State::Off);
  assert(collar.update(5, true, true, 1, 180) == State::Nearby);
  assert(collar.update(10, true, true, 2, 180) == State::Nearby);
  assert(collar.update(20, true, true, 0, 180) == State::Waiting);
  assert(collar.update(180019, true, true, 0, 180) == State::Waiting);
  assert(collar.update(180020, true, true, 0, 180) == State::Lost);
  assert(collar.update(180021, true, true, 2, 180) == State::Nearby);
  assert(collar.update(180022, true, false, 0, 180) == State::Paused);
  assert(collar.update(360023, true, true, 0, 180) == State::Waiting);
  assert(collar.update(UINT32_MAX - 99, false, true, 0, 1) == State::Off);
  assert(collar.update(UINT32_MAX - 99, true, true, 0, 1) == State::Waiting);
  assert(collar.update(899, true, true, 0, 1) == State::Waiting);
  assert(collar.update(900, true, true, 0, 1) == State::Lost);

  using namespace mesh::tracker;
  uint8_t payload[2 * CipherBlockLength - TagLength] = {};
  StatusRequest encoded;
  encoded.flags = FreshGps;
  encoded.latitude = -337456780;
  encoded.longitude = 1510567890;
  encoded.battery_mv = 3810;
  assert(makeStatusRequest(encoded, payload, sizeof(payload)) == RequestLength);
  StatusRequest decoded;
  assert(parseStatusRequest(payload, sizeof(payload), decoded));
  assert(decoded.flags == FreshGps && decoded.latitude == encoded.latitude
         && decoded.longitude == encoded.longitude && decoded.battery_mv == 3810);
  encoded.flags = GpsAttemptFailed;
  assert(makeStatusRequest(encoded, payload, sizeof(payload)) == 0);
  encoded.latitude = encoded.longitude = 0;
  assert(makeStatusRequest(encoded, payload, sizeof(payload)) == RequestLength);
  assert(parseStatusRequest(payload, sizeof(payload), decoded) && decoded.flags == GpsAttemptFailed);
}
