// Rotator behaviour shared by the serial, Alpaca and web interfaces.
//
// Angles:
//   physical    unwrapped degrees from home; travel limits apply to this
//   mechanical  physical, negated if Reverse is set, wrapped to 0-360
//   position    mechanical + sync offset, wrapped to 0-360 (ASCOM Position)
#pragma once
#include "settings.h"
#include "util.h"

namespace rotator {

struct Status {
  bool moving;
  double position;
  double mechanical;
  double target;  // in Position coordinates
  double physical;
  bool reverse;
  double stepSize;
  bool positionKnown;  // false until home is set, or after power loss in a move
  bool storageOk;
  bool homing;
  String homeResult;  // last homing: empty if none since start-up, "OK", or the error
  bool sensorHigh;
  uint16_t sensorMv;
};

bool begin();
void service();  // call every few milliseconds

Status status();
String statusJson();

Result move(double delta);  // relative, -360 < delta < 360
Result moveAbsolute(double position);
Result moveMechanical(double position);
Result sync(double position);
Result halt();
Result setReverse(bool reverse);
Result setHome();          // make the current orientation physical zero
Result confirmPosition();  // clear the "position unknown" warning
// Find home with the sensor, then go there. Returns at once; status().homing
// stays true until the edge is found, then the move home follows.
Result home();

// Validate, store and use new settings. Refused while moving.
Result applySettings(const Settings &s);

}  // namespace rotator
