// Host test for include/angles.h. Needs no hardware:
//   cl /EHsc /I include test\host\test_angles.cpp && test_angles.exe
#include <stdio.h>

#include <initializer_list>

#include "angles.h"

static int failures = 0;
#define CHECK(x)                                             \
  do {                                                       \
    if (!(x)) {                                              \
      printf("FAIL line %d: %s\n", __LINE__, #x);            \
      failures++;                                            \
    }                                                        \
  } while (0)

using namespace angles;

int main() {
  // wrap360 stays in [0, 360), including after conversion to float.
  CHECK(wrap360(0) == 0);
  CHECK(wrap360(360) == 0);
  CHECK(wrap360(-90) == 270);
  CHECK(wrap360(725) == 5);
  CHECK(wrap360(359.99999) == 0);
  CHECK(wrap360(-1e-9) == 0);
  for (double d = -1000; d < 1000; d += 0.00731) {
    const float f = (float)wrap360(d);
    if (f < 0.0f || f >= 360.0f) {
      CHECK(!"wrap360 out of range");
      break;
    }
  }

  const double spd = 10;  // steps per degree
  int32_t t = 0;

  // With limits, never cross the +/-180 cable boundary.
  CHECK(planTarget(1700, 190, spd, true, -180, 180, t) && t == -1700);
  CHECK(planTarget(1700, 180, spd, true, -180, 180, t) && t == 1800);
  CHECK(planTarget(-1700, 180, spd, true, -180, 180, t) && t == -1800);
  CHECK(planTarget(0, 725, spd, true, -180, 180, t) && t == 50);

  // With wider limits, take the nearest equivalent.
  CHECK(planTarget(1700, 190, spd, true, -270, 270, t) && t == 1900);

  // Unreachable angles are refused.
  CHECK(!planTarget(0, 180, spd, true, -90, 90, t));
  CHECK(planTarget(0, 270, spd, true, -90, 90, t) && t == -900);

  // From outside the limits, come back inside.
  CHECK(planTarget(2500, 100, spd, true, -180, 180, t) && t == 1000);

  // Without limits, go the shortest way and keep counting turns.
  CHECK(planTarget(3500, 10, spd, false, 0, 0, t) && t == 3700);
  CHECK(planTarget(100, 350, spd, false, 0, 0, t) && t == -100);

  // Full +/-180 travel reaches every angle and stays inside, at real ratios.
  for (double ratio : {1.0, 4.7, 5.5, 10.0}) {
    const double s = 4075.7728 * ratio / 360.0;
    const int32_t lim = (int32_t)lround(180 * s);
    for (int32_t cur = -lim; cur <= lim; cur += lim / 5) {
      for (double a = 0; a < 360; a += 0.37) {
        const bool ok = planTarget(cur, a, s, true, -180, 180, t);
        const bool near = ok && fabs(remainder(t / s - a, 360.0)) <= 0.5 / s + 1e-9;
        if (!ok || t < -lim || t > lim || !near) {
          CHECK(!"sweep failed");
          a = 360;
        }
      }
    }
  }

  // Backlash: off, direct, overshoot, and recovery when slack is unknown.
  CHECK(planVia(100, 50, 0, false) == 100);
  CHECK(planVia(100, 200, 20, true) == 100);
  CHECK(planVia(100, 50, 20, true) == 30);
  CHECK(planVia(100, 110, 20, false) == 90);
  CHECK(planVia(100, 200, 20, false) == 100);

  printf(failures ? "%d FAILED\n" : "all passed\n", failures);
  return failures != 0;
}
