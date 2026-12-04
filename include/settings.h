#pragma once
#include <Arduino.h>

#include "util.h"

struct Settings {
  // Identity and network (take effect after a restart)
  String name = "DIY Rotator";
  String hostname = "diyrotator";
  String wifiSsid;
  String wifiPass;
  String apPass = "diyrotator";

  // Mechanics. The common 28BYJ-48 gearbox is 63.68395:1, not exactly 64:1.
  double stepsPerRev = 4075.7728;  // half-steps per motor output shaft turn
  double gearRatio = 5.5;          // belt drive: motor output shaft turns per rotator turn
  int32_t maxSpeed = 500;          // half-steps/s
  int32_t accel = 500;             // half-steps/s^2
  int32_t backlash = 0;            // half-steps
  bool invert = false;             // swap motor direction to suit the gearing
  bool hold = false;               // keep the coils energised when idle
  bool fullSteps = false;          // drive in full steps (two coils) instead of half-steps

  // Cable protection, in unwrapped physical degrees from home
  bool limits = true;
  double limitMin = -180;
  double limitMax = 180;

  // Home sensor
  double homeOffset = 0;     // physical angle of the sensor's edge, in degrees from home
  bool homeAtStart = false;  // home at power-up, and at start-up if the position is unknown

  double stepsPerDegree() const { return stepsPerRev * gearRatio / 360.0; }
};

namespace settings {

void begin();
Settings get();

// Change one field of `s` from text, checking its own range.
Result setField(Settings &s, const String &key, const String &value);
// Checks that involve more than one field.
Result validate(const Settings &s);
// Persist. Callers should normally use rotator::applySettings().
Result save(const Settings &s);
Result factoryReset();

String toJson();  // passwords are never included

}  // namespace settings
