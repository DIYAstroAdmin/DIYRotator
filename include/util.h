#pragma once
#include <Arduino.h>

#include "config.h"

// Outcome of a command: an ASCOM error number (0 = success) and message.
struct Result {
  int code = ERR_NONE;
  String message;
  bool ok() const { return code == ERR_NONE; }
};

// Guards the rotator and settings, which are used from the motion, serial,
// HTTP and network tasks. Recursive, so locked functions may call each other.
class CoreLock {
 public:
  CoreLock() { xSemaphoreTakeRecursive(handle(), portMAX_DELAY); }
  ~CoreLock() { xSemaphoreGiveRecursive(handle()); }
  CoreLock(const CoreLock &) = delete;
  CoreLock &operator=(const CoreLock &) = delete;

 private:
  static SemaphoreHandle_t handle() {
    static SemaphoreHandle_t mutex = xSemaphoreCreateRecursiveMutex();
    return mutex;
  }
};

// Strict parsers: the whole string must be valid.
bool parseDouble(const String &text, double &out);  // rejects NaN and infinity
bool parseUint32(const String &text, uint32_t &out);
bool parseBool(const String &text, bool &out);  // true / false, any case

String jsonString(const String &text);  // quoted and escaped
inline const char *jsonBool(bool b) { return b ? "true" : "false"; }

String deviceUniqueId();
String deviceSuffix();  // last two bytes of the MAC, e.g. "A1B2"

// Restart shortly, leaving time to send the reply. Fails while moving.
Result requestRestart();
bool restartDue();
