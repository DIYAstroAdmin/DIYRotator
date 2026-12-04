// Interrupt driven half-step or full-step driver for a 28BYJ-48 on a ULN2003.
// Positions are always counted in half-steps; full-step mode moves two at a
// time between the two-coil phases, and ends moves on one of them.
#pragma once
#include <stdint.h>

namespace stepper {

bool begin(int32_t position, uint8_t phase);
// Speeds in half-steps/s. Only while idle.
void setProfile(uint32_t maxStepsPerSec, uint32_t accel, bool fullSteps);

// Travel to `via`, then to `target`. Only call while idle.
void move(int32_t via, int32_t target);
// Ramp down and stop, abandoning any remaining leg.
void stop();

bool running();
int32_t position();
int32_t target();  // where the motor will finally come to rest
uint8_t phase();
void setPosition(int32_t position);  // only while idle; does not move the rotor
void energise();
void release();  // de-energise the coils

// Position copy in RTC RAM, which survives resets but not power loss.
// Must be called before begin().
bool recover(int32_t &position, uint8_t &phase);

}  // namespace stepper
