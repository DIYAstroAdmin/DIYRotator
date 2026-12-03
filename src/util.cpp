#include "util.h"

#include <errno.h>
#include <esp_mac.h>
#include <math.h>

#include "rotator.h"

bool parseDouble(const String &text, double &out) {
  // Only plain decimal notation; strtod alone would also accept hex and "nan".
  if (text.isEmpty() || strspn(text.c_str(), "+-.0123456789eE") != text.length()) return false;
  char *end = nullptr;
  const double v = strtod(text.c_str(), &end);
  if (*end != '\0' || !isfinite(v)) return false;
  out = v;
  return true;
}

bool parseUint32(const String &text, uint32_t &out) {
  if (text.isEmpty() || strspn(text.c_str(), "0123456789") != text.length()) return false;
  errno = 0;
  const unsigned long long v = strtoull(text.c_str(), nullptr, 10);
  if (errno != 0 || v > UINT32_MAX) return false;
  out = (uint32_t)v;
  return true;
}

bool parseBool(const String &text, bool &out) {
  if (text.equalsIgnoreCase("true")) {
    out = true;
  } else if (text.equalsIgnoreCase("false")) {
    out = false;
  } else {
    return false;
  }
  return true;
}

String jsonString(const String &text) {
  String out = "\"";
  for (size_t i = 0; i < text.length(); i++) {
    const char c = text[i];
    if (c == '"' || c == '\\') {
      out += '\\';
      out += c;
    } else if ((uint8_t)c < 0x20) {
      char buf[8];
      snprintf(buf, sizeof(buf), "\\u%04x", c);
      out += buf;
    } else {
      out += c;
    }
  }
  return out + "\"";
}

static void readMac(uint8_t mac[6]) { esp_read_mac(mac, ESP_MAC_WIFI_STA); }

String deviceUniqueId() {
  uint8_t mac[6];
  readMac(mac);
  char buf[40];
  snprintf(buf, sizeof(buf), "diyrotator-%02x%02x%02x%02x%02x%02x", mac[0], mac[1], mac[2],
           mac[3], mac[4], mac[5]);
  return buf;
}

String deviceSuffix() {
  uint8_t mac[6];
  readMac(mac);
  char buf[8];
  snprintf(buf, sizeof(buf), "%02X%02X", mac[4], mac[5]);
  return buf;
}

static uint32_t restartAt = 0;
static bool restartPending = false;

Result requestRestart() {
  CoreLock lock;
  if (rotator::status().moving) {
    return {ERR_INVALID_OPERATION, "Cannot restart while the rotator is moving"};
  }
  restartAt = millis() + 1000;
  restartPending = true;
  return {};
}

bool restartDue() {
  CoreLock lock;
  // Hold off if a move was started after the restart was requested.
  return restartPending && (int32_t)(millis() - restartAt) >= 0 && !rotator::status().moving;
}
