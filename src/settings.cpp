#include "settings.h"

#include <Preferences.h>

namespace settings {
namespace {

constexpr const char *NVS_NAMESPACE = "settings";

Settings current;

// Exactly one member pointer is set. For text, min/max are lengths in bytes.
// Keys double as NVS keys, so they are limited to 15 characters.
struct Field {
  const char *key;
  String Settings::*text;
  double Settings::*real;
  int32_t Settings::*integer;
  bool Settings::*flag;
  double min;
  double max;
  bool secret;
};

Field textField(const char *key, String Settings::*m, int min, int max, bool secret = false) {
  return {key, m, nullptr, nullptr, nullptr, (double)min, (double)max, secret};
}
Field realField(const char *key, double Settings::*m, double min, double max) {
  return {key, nullptr, m, nullptr, nullptr, min, max, false};
}
Field intField(const char *key, int32_t Settings::*m, int min, int max) {
  return {key, nullptr, nullptr, m, nullptr, (double)min, (double)max, false};
}
Field flagField(const char *key, bool Settings::*m) {
  return {key, nullptr, nullptr, nullptr, m, 0, 0, false};
}

const Field FIELDS[] = {
    textField("name", &Settings::name, 1, 32),
    textField("hostname", &Settings::hostname, 1, 31),
    textField("wifiSsid", &Settings::wifiSsid, 0, 32),
    textField("wifiPass", &Settings::wifiPass, 0, 63, true),
    textField("apPass", &Settings::apPass, 8, 63, true),
    realField("stepsPerRev", &Settings::stepsPerRev, 100, 100000),
    realField("gearRatio", &Settings::gearRatio, 0.1, 1000),
    intField("maxSpeed", &Settings::maxSpeed, 50, 1000),
    intField("accel", &Settings::accel, 50, 5000),
    intField("backlash", &Settings::backlash, 0, 5000),
    flagField("invert", &Settings::invert),
    flagField("hold", &Settings::hold),
    flagField("fullSteps", &Settings::fullSteps),
    flagField("limits", &Settings::limits),
    realField("limitMin", &Settings::limitMin, -720, 720),
    realField("limitMax", &Settings::limitMax, -720, 720),
    realField("homeOffset", &Settings::homeOffset, -360, 360),
    flagField("homeAtStart", &Settings::homeAtStart),
};

String fieldText(const Settings &s, const Field &f) {
  if (f.text) return s.*f.text;
  if (f.real) return String(s.*f.real, 6);
  if (f.integer) return String((int)(s.*f.integer));
  return jsonBool(s.*f.flag);
}

Result invalid(const String &message) { return {ERR_INVALID_VALUE, message}; }

}  // namespace

Result setField(Settings &s, const String &key, const String &value) {
  for (const Field &f : FIELDS) {
    if (key != f.key) continue;

    if (f.flag) {
      bool v;
      if (!parseBool(value, v)) return invalid(key + " must be true or false");
      s.*f.flag = v;
      return {};
    }
    if (f.text) {
      if (value.length() < f.min || value.length() > f.max) {
        return invalid(key + " must be " + String((int)f.min) + " to " + String((int)f.max) +
                       " characters");
      }
      for (size_t i = 0; i < value.length(); i++) {
        if ((uint8_t)value[i] < 0x20) return invalid(key + " contains control characters");
      }
      s.*f.text = value;
      return {};
    }
    double v;
    if (!parseDouble(value, v) || v < f.min || v > f.max || (f.integer && v != floor(v))) {
      return invalid(key + " must be " + (f.integer ? "a whole number " : "") + "from " +
                     String(f.min, f.integer ? 0 : 1) + " to " +
                     String(f.max, f.integer ? 0 : 1));
    }
    if (f.real) {
      s.*f.real = v;
    } else {
      s.*f.integer = (int32_t)v;
    }
    return {};
  }
  return invalid("Unknown setting: " + key);
}

Result validate(const Settings &s) {
  for (size_t i = 0; i < s.hostname.length(); i++) {
    const char c = s.hostname[i];
    const bool edge = i == 0 || i == s.hostname.length() - 1;
    if (!isalnum((unsigned char)c) && (c != '-' || edge)) {
      return invalid("hostname may only contain letters, digits and inner hyphens");
    }
  }
  if (!s.wifiPass.isEmpty() && s.wifiPass.length() < 8) {
    return invalid("wifiPass must be empty or at least 8 characters");
  }
  if (s.limitMax - s.limitMin < 1) return invalid("limitMax must be greater than limitMin");
  if (s.backlash / s.stepsPerDegree() > 10) {
    return invalid("backlash must not exceed 10 degrees of rotator travel");
  }
  return {};
}

void begin() {
  CoreLock lock;
  Preferences prefs;
  if (!prefs.begin(NVS_NAMESPACE, true)) return;  // nothing saved yet
  Settings loaded;
  for (const Field &f : FIELDS) {
    if (prefs.isKey(f.key)) setField(loaded, f.key, prefs.getString(f.key));
  }
  prefs.end();
  if (validate(loaded).ok()) current = loaded;
}

Settings get() {
  CoreLock lock;
  return current;
}

Result save(const Settings &s) {
  CoreLock lock;
  Preferences prefs;
  bool ok = prefs.begin(NVS_NAMESPACE, false);
  for (const Field &f : FIELDS) {
    if (!ok) break;
    const String value = fieldText(s, f);
    if (value != fieldText(current, f) || !prefs.isKey(f.key)) {
      ok = prefs.putString(f.key, value) == value.length();
    }
  }
  prefs.end();
  if (!ok) return {ERR_INVALID_OPERATION, "Could not write settings to flash"};
  current = s;
  return {};
}

Result factoryReset() {
  CoreLock lock;
  Preferences prefs;
  const bool ok = prefs.begin(NVS_NAMESPACE, false) && prefs.clear();
  prefs.end();
  if (!ok) return {ERR_INVALID_OPERATION, "Could not clear settings"};
  return {};
}

String toJson() {
  const Settings s = get();
  String out = "{";
  for (const Field &f : FIELDS) {
    if (f.secret) continue;
    if (out.length() > 1) out += ',';
    out += jsonString(f.key) + ":";
    out += f.text ? jsonString(s.*f.text) : fieldText(s, f);
  }
  return out + "}";
}

}  // namespace settings
