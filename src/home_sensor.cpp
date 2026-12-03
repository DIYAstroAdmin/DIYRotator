#include "home_sensor.h"

#include <Arduino.h>

#include <atomic>

#include "config.h"

namespace home_sensor {
namespace {

constexpr int SAMPLES = 4;  // averaged per reading, to reduce ADC noise

std::atomic<uint16_t> lastMv{0};
std::atomic<bool> level{false};
std::atomic<bool> valid{false};

}  // namespace

void begin() {
  pinMode(PIN_HOME, INPUT);
  analogSetPinAttenuation(PIN_HOME, ADC_11db);  // full 0-3.3 V range
}

uint16_t sample() {
  uint32_t sum = 0;
  for (int i = 0; i < SAMPLES; i++) sum += analogReadMilliVolts(PIN_HOME);
  const uint16_t mv = sum / SAMPLES;
  lastMv = mv;
  if (!valid) {
    level = mv >= HOME_EDGE_MV;
    valid = true;
  } else if (mv > HOME_HIGH_MV) {
    level = true;
  } else if (mv < HOME_LOW_MV) {
    level = false;
  }
  return mv;
}

uint16_t millivolts() { return lastMv; }
bool high() { return level; }
bool ready() { return valid; }

}  // namespace home_sensor
