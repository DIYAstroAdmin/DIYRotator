// QRE1113 home sensor: an analog level that is high for half a rotator turn
// and low for the other half. Home is the high-to-low edge, travelling in the
// direction of increasing physical angle.
#pragma once
#include <stdint.h>

namespace home_sensor {

void begin();
// Read the sensor and update the level. Call only from the motion task.
// Returns the reading in millivolts.
uint16_t sample();

uint16_t millivolts();  // latest reading
bool high();            // level with hysteresis between HOME_LOW_MV and HOME_HIGH_MV
bool ready();           // at least one reading taken

}  // namespace home_sensor
