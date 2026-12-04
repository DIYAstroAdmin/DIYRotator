#include "rotator.h"

#include <Preferences.h>

#include <esp_system.h>

#include "angles.h"
#include "home_sensor.h"
#include "stepper.h"

namespace rotator {
namespace {

constexpr uint32_t STATE_VERSION = 1;
constexpr uint32_t RELEASE_DELAY_MS = 250;
constexpr double HOME_SEARCH_DEG = 400;  // more than a turn: no edge in this means a fault
constexpr double HOME_BACKOFF_DEG = 5;   // run-up before the edge, plus the backlash

// Saved as one blob so it is always self-consistent. Flash is only written
// before a move starts and after it ends, because flash operations can delay
// the step interrupt.
struct State {
  uint32_t version;
  int32_t steps;
  uint8_t phase;  // coil phase, so the rotor does not jump at power-up
  bool clean;     // false while moving
  bool known;
  bool engaged;  // gear slack is taken up in the positive motor direction
  bool reverse;
  double skyOffset;
};

State state = {};
bool storageOk = true;
bool moveOpen = false;  // a move was started and its end is not yet saved
bool halted = false;
bool pending = false;  // go to pendingDeg once the motor has stopped
double pendingDeg = 0;  // physical angle, any turn
bool releaseScheduled = false;
uint32_t releaseAt = 0;

// Homing. The edge is always approached in the direction of increasing
// physical angle, after a run-up long enough to take up the gear slack:
//   Seek     only if the sensor reads low: go back until it reads high
//   Backoff  go back a little further, for the run-up
//   Search   go forward until the sensor falls from high to low
enum class Homing : uint8_t { Idle, Seek, Backoff, Search };
Homing homing = Homing::Idle;
int homeDir = 1;         // motor step direction of increasing physical angle
bool homeFound = false;  // Seek: sensor read high. Search: edge found.
bool homeArmed = false;  // Search: sensor has read high, so the next fall is the edge
bool haveEdge = false;
double homeEdge = 0;  // step position where the reading crossed HOME_EDGE_MV
uint16_t prevMv = 0;
int32_t prevSteps = 0;
String homeResult;
bool homeAtStartDue = false;

double stepsPerDeg() { return settings::get().stepsPerDegree(); }
int32_t degSteps(double deg) { return (int32_t)lround(deg * stepsPerDeg()); }
int motorSign() { return settings::get().invert ? -1 : 1; }
int reverseSign() { return state.reverse ? -1 : 1; }

double physicalAt(int32_t steps) { return motorSign() * steps / stepsPerDeg(); }
double skyFromPhysical(double phys) { return reverseSign() * phys + state.skyOffset; }
double skyNow() { return skyFromPhysical(physicalAt(stepper::position())); }

void saveState(bool clean) {
  state.version = STATE_VERSION;
  state.steps = stepper::position();
  state.phase = stepper::phase();
  state.clean = clean;
  Preferences prefs;
  storageOk = prefs.begin("state", false) &&
              prefs.putBytes("state", &state, sizeof(state)) == sizeof(state);
  prefs.end();
}

// Change how angles are derived without changing the reported sky Position.
template <typename F>
void keepingSkyPosition(F change) {
  const double sky = skyNow();
  change();
  state.skyOffset = remainder(sky - reverseSign() * physicalAt(stepper::position()), 360.0);
}

bool plan(double physDeg, int32_t &target) {
  const Settings s = settings::get();
  int32_t planned;
  if (!angles::planTarget(motorSign() * stepper::position(), physDeg, s.stepsPerDegree(),
                          s.limits, s.limitMin, s.limitMax, planned)) {
    return false;
  }
  target = motorSign() * planned;
  return true;
}

void launch(int32_t via, int32_t target) {
  halted = false;
  moveOpen = true;
  releaseScheduled = false;
  saveState(false);
  stepper::move(via, target);
}

void start(int32_t target) {
  const int32_t cur = stepper::position();
  const int32_t via =
      angles::planVia(cur, target, settings::get().backlash, state.engaged);
  if (via == cur && target == cur) return;
  launch(via, target);
}

// ------------------------------------------------------------------ homing

void homeMove(int dir, int32_t steps) {
  const int32_t target = stepper::position() + dir * homeDir * steps;
  launch(target, target);
}

void startBackoff() {
  homing = Homing::Backoff;
  homeMove(-1, degSteps(HOME_BACKOFF_DEG) + settings::get().backlash);
}

void startSearch() {
  homing = Homing::Search;
  homeFound = false;
  homeArmed = false;
  haveEdge = false;
  prevMv = 0;
  homeMove(1, degSteps(HOME_SEARCH_DEG));
}

void homeFailed(const char *message) {
  homing = Homing::Idle;
  homeResult = message;
}

// Renumber the steps so that the edge is at physical homeOffset, then go home.
void finishHoming() {
  const Settings s = settings::get();
  double edge = homeEdge;
  // Step positions assume the slack is taken up in the positive motor
  // direction. Found while turning the other way, the edge is `backlash`
  // further on in those terms.
  if (homeDir < 0) edge += s.backlash;
  const int32_t newPos =
      stepper::position() - (int32_t)lround(edge) + homeDir * degSteps(s.homeOffset);
  homing = Homing::Idle;
  homeResult = "OK";
  keepingSkyPosition([&] { stepper::setPosition(newPos); });
  state.known = true;
  state.engaged = false;
  saveState(true);
  int32_t target;
  if (plan(0, target)) start(target);
}

// During a homing move: watch the sensor and stop when the phase is done.
void watchHoming(int32_t steps, uint16_t mv) {
  if (homeFound) return;
  const bool high = home_sensor::high();
  if (homing == Homing::Seek && high) {
    homeFound = true;
    stepper::stop();
  } else if (homing == Homing::Search) {
    if (high) homeArmed = true;
    if (homeArmed && prevMv > HOME_EDGE_MV && mv <= HOME_EDGE_MV) {
      // Interpolate between the two readings for sub-sample precision.
      homeEdge = prevSteps + (double)(steps - prevSteps) * (prevMv - HOME_EDGE_MV) / (prevMv - mv);
      haveEdge = true;
    }
    if (homeArmed && !high) {
      if (!haveEdge) homeEdge = steps;
      homeFound = true;
      stepper::stop();
    }
  }
  prevMv = mv;
  prevSteps = steps;
}

// After a homing move has stopped: start the next phase.
void continueHoming() {
  switch (homing) {
    case Homing::Seek:
      if (homeFound) {
        startBackoff();
      } else {
        homeFailed("The home sensor never read high. Check its wiring.");
      }
      break;
    case Homing::Backoff:
      startSearch();
      break;
    case Homing::Search:
      if (homeFound) {
        finishHoming();
      } else {
        homeFailed("No home edge found in more than a turn. Check the sensor.");
      }
      break;
    case Homing::Idle:
      break;
  }
}

// Finish a completed move and start any move that was waiting for it.
void update() {
  if (moveOpen && !stepper::running()) {
    moveOpen = false;
    state.engaged = !halted && homing == Homing::Idle;
    saveState(true);
    releaseScheduled = !settings::get().hold;
    releaseAt = millis() + RELEASE_DELAY_MS;
  }
  if (homing != Homing::Idle && !moveOpen) continueHoming();
  if (pending && !moveOpen) {
    pending = false;
    int32_t target;
    if (plan(pendingDeg, target)) start(target);
  }
}

bool busy() {
  update();
  return moveOpen || pending || homing != Homing::Idle;
}

Result goTo(double mechDeg) {
  update();
  if (homing != Homing::Idle) {
    return {ERR_INVALID_OPERATION, "Not allowed while homing. Stop first."};
  }
  const double physDeg = fmod(reverseSign() * mechDeg, 360.0);
  int32_t target;
  if (!plan(physDeg, target)) {
    return {ERR_INVALID_VALUE, "That angle is outside the configured travel limits"};
  }
  if (moveOpen) {
    pendingDeg = physDeg;
    pending = true;
    halted = true;
    stepper::stop();
  } else {
    start(target);
  }
  return {};
}

Result checkAngle(double deg) {
  if (deg >= 0 && deg < 360) return {};
  return {ERR_INVALID_VALUE, "Position must be at least 0 and less than 360 degrees"};
}

Result checkIdle() {
  if (!busy()) return {};
  return {ERR_INVALID_OPERATION, "Not allowed while the rotator is moving"};
}

Result stored() {
  saveState(true);
  if (storageOk) return {};
  return {ERR_INVALID_OPERATION, "Could not write the rotator state to flash"};
}

}  // namespace

bool begin() {
  CoreLock lock;
  Preferences prefs;
  State saved = {};
  if (prefs.begin("state", true)) {
    if (prefs.getBytesLength("state") == sizeof(saved) &&
        prefs.getBytes("state", &saved, sizeof(saved)) == sizeof(saved) &&
        saved.version == STATE_VERSION && isfinite(saved.skyOffset)) {
      state = saved;
    }
    prefs.end();
  }

  // Reset part way through a move: RTC RAM has the exact position unless power
  // was lost. (A first boot has version 0 and simply starts as "unknown".)
  const bool interrupted = state.version == STATE_VERSION && !state.clean;
  if (interrupted) {
    state.engaged = false;
    if (!stepper::recover(state.steps, state.phase)) state.known = false;
  }

  const Settings s = settings::get();
  if (!stepper::begin(state.steps, state.phase)) return false;
  stepper::setProfile(s.maxSpeed, s.accel, s.fullSteps);
  if (interrupted) saveState(true);
  if (s.hold) stepper::energise();
  home_sensor::begin();
  homeAtStartDue = s.homeAtStart && (esp_reset_reason() == ESP_RST_POWERON || !state.known);
  return true;
}

void service() {
  const int32_t steps = stepper::position();
  const uint16_t mv = home_sensor::sample();
  CoreLock lock;
  if (homing != Homing::Idle && moveOpen) watchHoming(steps, mv);
  update();
  if (homeAtStartDue) {
    homeAtStartDue = false;
    home();
  }
  if (releaseScheduled && (int32_t)(millis() - releaseAt) >= 0) {
    releaseScheduled = false;
    stepper::release();
  }
}

Status status() {
  CoreLock lock;
  Status st;
  st.moving = busy();
  const double phys = physicalAt(stepper::position());
  // A homing move's target is only a travel limit, so it is not reported.
  const double targetPhys = pending                      ? pendingDeg
                            : homing != Homing::Idle ? phys
                                                     : physicalAt(stepper::target());
  st.physical = phys;
  st.mechanical = angles::wrap360(reverseSign() * phys);
  st.position = angles::wrap360(skyFromPhysical(phys));
  st.target = angles::wrap360(skyFromPhysical(targetPhys));
  st.reverse = state.reverse;
  st.stepSize = (settings::get().fullSteps ? 2.0 : 1.0) / stepsPerDeg();
  st.positionKnown = state.known;
  st.storageOk = storageOk;
  st.homing = homing != Homing::Idle;
  st.homeResult = homeResult;
  st.sensorHigh = home_sensor::high();
  st.sensorMv = home_sensor::millivolts();
  return st;
}

String statusJson() {
  const Status s = status();
  char buf[400];
  snprintf(buf, sizeof(buf),
           "{\"moving\":%s,\"position\":%.4f,\"mechanical\":%.4f,\"target\":%.4f,"
           "\"physical\":%.4f,\"reverse\":%s,\"stepSize\":%.6f,\"positionKnown\":%s,"
           "\"storageOk\":%s,\"homing\":%s,\"sensorHigh\":%s,\"sensorMv\":%u,\"homeResult\":",
           jsonBool(s.moving), s.position, s.mechanical, s.target, s.physical,
           jsonBool(s.reverse), s.stepSize, jsonBool(s.positionKnown), jsonBool(s.storageOk),
           jsonBool(s.homing), jsonBool(s.sensorHigh), (unsigned)s.sensorMv);
  return buf + jsonString(s.homeResult) + "}";
}

Result move(double delta) {
  if (!(delta > -360 && delta < 360)) {
    return {ERR_INVALID_VALUE, "Relative move must be between -360 and 360 degrees"};
  }
  CoreLock lock;
  return goTo(reverseSign() * physicalAt(stepper::position()) + delta);
}

Result moveAbsolute(double position) {
  const Result r = checkAngle(position);
  if (!r.ok()) return r;
  CoreLock lock;
  return goTo(position - state.skyOffset);
}

Result moveMechanical(double position) {
  const Result r = checkAngle(position);
  if (!r.ok()) return r;
  CoreLock lock;
  return goTo(position);
}

Result sync(double position) {
  Result r = checkAngle(position);
  if (!r.ok()) return r;
  CoreLock lock;
  r = checkIdle();
  if (!r.ok()) return r;
  state.skyOffset =
      remainder(position - reverseSign() * physicalAt(stepper::position()), 360.0);
  return stored();
}

Result halt() {
  CoreLock lock;
  update();
  pending = false;
  if (homing != Homing::Idle) homeFailed("Stopped before home was found");
  if (moveOpen) {
    halted = true;
    stepper::stop();
  }
  return {};
}

Result setReverse(bool reverse) {
  CoreLock lock;
  if (reverse == state.reverse) return {};
  const Result r = checkIdle();
  if (!r.ok()) return r;
  keepingSkyPosition([&] { state.reverse = reverse; });
  return stored();
}

Result setHome() {
  CoreLock lock;
  const Result r = checkIdle();
  if (!r.ok()) return r;
  keepingSkyPosition([] { stepper::setPosition(0); });
  state.known = true;
  return stored();
}

Result confirmPosition() {
  CoreLock lock;
  const Result r = checkIdle();
  if (!r.ok()) return r;
  state.known = true;
  return stored();
}

Result home() {
  CoreLock lock;
  const Result r = checkIdle();
  if (!r.ok()) return r;
  if (!home_sensor::ready()) {
    return {ERR_INVALID_OPERATION, "The home sensor has not been read yet. Try again."};
  }
  homeDir = motorSign();
  homeResult = "";
  homeFound = false;
  if (home_sensor::high()) {
    startBackoff();
  } else {
    homing = Homing::Seek;
    homeMove(-1, degSteps(HOME_SEARCH_DEG));
  }
  return {};
}

Result applySettings(const Settings &s) {
  Result r = settings::validate(s);
  if (!r.ok()) return r;
  CoreLock lock;
  r = checkIdle();
  if (!r.ok()) return r;

  const Settings old = settings::get();
  keepingSkyPosition([&] { r = settings::save(s); });
  if (!r.ok()) return r;

  stepper::setProfile(s.maxSpeed, s.accel, s.fullSteps);
  if (s.backlash != old.backlash) state.engaged = false;
  if (s.hold) {
    releaseScheduled = false;
    stepper::energise();
  } else {
    stepper::release();
  }
  return stored();
}

}  // namespace rotator
