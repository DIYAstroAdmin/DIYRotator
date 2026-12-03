// Pure angle / travel planning maths. No Arduino dependencies: host tested
// by test/host/test_angles.cpp.
#pragma once
#include <math.h>
#include <stdint.h>

namespace angles {

// Wrap to [0, 360). The result is rounded to 1e-4 deg first, because ASCOM
// clients read it as a float and 359.99999 would otherwise become 360.0.
inline double wrap360(double deg) {
  double r = fmod(deg, 360.0);
  if (r < 0) r += 360.0;
  r = round(r * 1e4) / 1e4;
  return r >= 360.0 ? 0.0 : r;
}

// Choose the step position for a physical angle (any turn).
//  - limits on:  the equivalent angle inside [minDeg, maxDeg] nearest to the
//                current position; false if there is none.
//  - limits off: the shortest way round.
// Step positions are unwrapped, so travel limits bound total cable twist.
inline bool planTarget(int32_t curSteps, double targetDeg, double stepsPerDeg, bool limits,
                       double minDeg, double maxDeg, int32_t &out) {
  const double cur = curSteps / stepsPerDeg;
  if (!limits) {
    out = (int32_t)lround((cur + remainder(targetDeg - cur, 360.0)) * stepsPerDeg);
    return true;
  }
  const double eps = 0.5 / stepsPerDeg;  // tolerate half a step of rounding
  const int kMin = (int)ceil((minDeg - eps - targetDeg) / 360.0);
  const int kMax = (int)floor((maxDeg + eps - targetDeg) / 360.0);
  bool found = false;
  double best = 0;
  for (int k = kMin; k <= kMax; k++) {
    const double c = targetDeg + 360.0 * k;
    if (!found || fabs(c - cur) < fabs(best - cur)) {
      best = c;
      found = true;
    }
  }
  if (found) out = (int32_t)lround(best * stepsPerDeg);
  return found;
}

// Backlash: every move finishes travelling in the positive direction with the
// gear slack taken up. Returns the intermediate position to visit first (equal
// to cur when the move can go direct).
inline int32_t planVia(int32_t cur, int32_t target, int32_t backlash, bool engaged) {
  if (backlash <= 0) return cur;
  if (engaged && target >= cur) return cur;
  const int32_t start = target - backlash;
  return start < cur ? start : cur;
}

}  // namespace angles
