#include "stepper.h"

#include <Arduino.h>
#include <driver/gptimer.h>
#include <esp_system.h>
#include <soc/gpio_reg.h>

#include "config.h"

namespace stepper {
namespace {

constexpr uint32_t TIMER_HZ = 1000000;
constexpr uint32_t START_SPEED = 200;          // half-steps/s, always safe to start at
constexpr uint32_t REVERSAL_PAUSE_US = 50000;  // let the gear train settle
constexpr int MAX_RAMP = 512;
constexpr uint32_t RTC_MAGIC = 0x524F5431;

constexpr uint32_t COIL1 = 1u << PIN_IN1;
constexpr uint32_t COIL2 = 1u << PIN_IN2;
constexpr uint32_t COIL3 = 1u << PIN_IN3;
constexpr uint32_t COIL4 = 1u << PIN_IN4;
constexpr uint32_t ALL_PINS = COIL1 | COIL2 | COIL3 | COIL4;

// Half-step sequence as GPIO masks. In DRAM for consistent step timing.
DRAM_ATTR const uint32_t COILS[8] = {
    COIL1, COIL1 | COIL2, COIL2, COIL2 | COIL3, COIL3, COIL3 | COIL4, COIL4, COIL4 | COIL1,
};

struct RtcState {
  uint32_t magic;
  int32_t position;
  uint32_t phase;
  uint32_t check;
};
RTC_NOINIT_ATTR RtcState rtc;

portMUX_TYPE mux = portMUX_INITIALIZER_UNLOCKED;
gptimer_handle_t timer = nullptr;

// Shared with the ISR; guarded by mux.
volatile int32_t pos = 0;
volatile int32_t legTarget = 0;
volatile int32_t finalTarget = 0;
volatile uint32_t phaseIdx = 0;
volatile int rampLevel = 0;
volatile bool active = false;

// Only rewritten while idle.
DRAM_ATTR uint32_t rampUs[MAX_RAMP];  // step interval after n acceleration steps
volatile int rampLen = 1;
volatile bool fullSteps = false;  // ramp entries are then per full step

// In full-step mode the rotor must come to rest on a two-coil (odd) phase.
// If `to` would end on a one-coil phase, move it a half-step further from
// `from`, or in direction `dir` if they are equal.
int32_t alignFull(int32_t from, uint32_t phase, int32_t to, int dir) {
  if (((phase + (uint32_t)(to - from)) & 1) == 0) to += to > from ? 1 : to < from ? -1 : dir;
  return to;
}

inline __attribute__((always_inline)) uint32_t checksum(int32_t position, uint32_t phase) {
  return RTC_MAGIC ^ (uint32_t)position ^ (phase << 24);
}

inline __attribute__((always_inline)) void writeCoils(uint32_t mask) {
  REG_WRITE(GPIO_OUT_W1TC_REG, ALL_PINS & ~mask);
  REG_WRITE(GPIO_OUT_W1TS_REG, mask);
}

inline __attribute__((always_inline)) void saveRtc() {
  rtc.position = pos;
  rtc.phase = phaseIdx;
  rtc.check = checksum(pos, phaseIdx);
  rtc.magic = RTC_MAGIC;
}

bool IRAM_ATTR onAlarm(gptimer_handle_t t, const gptimer_alarm_event_data_t *e, void *) {
  uint32_t interval = 1000;
  portENTER_CRITICAL_ISR(&mux);
  if (active && pos == legTarget) {
    rampLevel = 0;
    if (legTarget != finalTarget) {
      legTarget = finalTarget;
      interval = REVERSAL_PAUSE_US;
    } else {
      active = false;
    }
  } else if (active) {
    const int dir = legTarget > pos ? 1 : -1;
    // Full steps go between the two-coil phases. From a one-coil phase (after
    // half-stepping), or with one half-step left, take a half-step instead.
    const int stride = fullSteps ? 2 : 1;
    const int inc = fullSteps && (phaseIdx & 1) && dir * (legTarget - pos) >= 2 ? 2 : 1;
    pos = pos + dir * inc;
    phaseIdx = (phaseIdx + dir * inc) & 7;
    writeCoils(COILS[phaseIdx]);
    saveRtc();

    const int32_t remaining = dir * (legTarget - pos) / stride;  // in ramp steps
    if (remaining <= rampLevel) {
      if (rampLevel > 0) rampLevel = rampLevel - 1;
    } else if (rampLevel < rampLen - 1) {
      rampLevel = rampLevel + 1;
    }
    interval = rampUs[rampLevel];
  }
  const bool again = active;
  portEXIT_CRITICAL_ISR(&mux);

  if (again) {
    // Schedule from now, not from the previous alarm: if a flash operation
    // delayed this interrupt, a burst of catch-up steps would stall the motor.
    uint64_t now = e->count_value;
    gptimer_get_raw_count(t, &now);
    gptimer_alarm_config_t alarm = {};
    alarm.alarm_count = now + interval;
    gptimer_set_alarm_action(t, &alarm);
  }
  // When finished, leave the alarm disarmed (hardware disarms it on firing).
  return false;
}

}  // namespace

bool begin(int32_t position, uint8_t phase) {
  // Latch the outputs low before enabling them so the coils never glitch on.
  writeCoils(0);
  for (uint8_t pin : {PIN_IN1, PIN_IN2, PIN_IN3, PIN_IN4}) {
    pinMode(pin, OUTPUT);
    digitalWrite(pin, LOW);
  }
  pos = position;
  legTarget = position;
  finalTarget = position;
  phaseIdx = phase & 7;
  saveRtc();

  gptimer_config_t cfg = {};
  cfg.clk_src = GPTIMER_CLK_SRC_DEFAULT;
  cfg.direction = GPTIMER_COUNT_UP;
  cfg.resolution_hz = TIMER_HZ;
  if (gptimer_new_timer(&cfg, &timer) != ESP_OK) return false;
  gptimer_event_callbacks_t cbs = {};
  cbs.on_alarm = onAlarm;
  return gptimer_register_event_callbacks(timer, &cbs, nullptr) == ESP_OK &&
         gptimer_enable(timer) == ESP_OK && gptimer_start(timer) == ESP_OK;
}

void setProfile(uint32_t vmax, uint32_t accel, bool full) {
  // The ramp is in the units of one interrupt: a full step moves two
  // half-steps, so the same angular speed needs half the step rate.
  uint32_t v0 = min(vmax, START_SPEED);
  if (full) {
    vmax = max<uint32_t>(vmax / 2, 1);
    accel = max<uint32_t>(accel / 2, 1);
    v0 = max<uint32_t>(v0 / 2, 1);
  }
  fullSteps = full;
  int n = 0;
  while (n < MAX_RAMP) {
    const float v = sqrtf((float)v0 * v0 + 2.0f * accel * n);
    if (v >= vmax) {
      rampUs[n++] = TIMER_HZ / vmax;
      break;
    }
    rampUs[n++] = (uint32_t)(TIMER_HZ / v);
  }
  rampLen = n;
}

void move(int32_t via, int32_t target) {
  portENTER_CRITICAL(&mux);
  if (!active && fullSteps) {
    const bool oneLeg = via == target;
    via = alignFull(pos, phaseIdx, via, target >= pos ? 1 : -1);
    target = oneLeg ? via : alignFull(via, phaseIdx + (uint32_t)(via - pos), target, 1);
  }
  const bool start = !active && (via != pos || target != pos);
  if (start) {
    legTarget = via;
    finalTarget = target;
    rampLevel = 0;
    active = true;
    writeCoils(COILS[phaseIdx]);
  }
  portEXIT_CRITICAL(&mux);
  if (!start) return;

  uint64_t now = 0;
  gptimer_get_raw_count(timer, &now);
  gptimer_alarm_config_t alarm = {};
  alarm.alarm_count = now + 5000;  // let the rotor settle on the energised phase
  gptimer_set_alarm_action(timer, &alarm);
}

void stop() {
  portENTER_CRITICAL(&mux);
  if (active) {
    const int32_t remaining = legTarget - pos;
    const int32_t braking = rampLevel * (fullSteps ? 2 : 1);
    if (remaining > braking) {
      legTarget = pos + braking;
    } else if (remaining < -braking) {
      legTarget = pos - braking;
    }
    finalTarget = legTarget;
  }
  portEXIT_CRITICAL(&mux);
}

bool running() { return active; }
int32_t position() { return pos; }
int32_t target() { return finalTarget; }
uint8_t phase() { return phaseIdx; }

void setPosition(int32_t position) {
  portENTER_CRITICAL(&mux);
  if (!active) {
    pos = position;
    legTarget = position;
    finalTarget = position;
    saveRtc();
  }
  portEXIT_CRITICAL(&mux);
}

void energise() {
  portENTER_CRITICAL(&mux);
  if (!active) writeCoils(COILS[phaseIdx]);
  portEXIT_CRITICAL(&mux);
}

void release() {
  portENTER_CRITICAL(&mux);
  if (!active) writeCoils(0);
  portEXIT_CRITICAL(&mux);
}

bool recover(int32_t &position, uint8_t &phase) {
  if (esp_reset_reason() == ESP_RST_POWERON) return false;
  if (rtc.magic != RTC_MAGIC || rtc.phase > 7) return false;
  if (rtc.check != checksum(rtc.position, rtc.phase)) return false;
  position = rtc.position;
  phase = rtc.phase;
  return true;
}

}  // namespace stepper
