#pragma once
#include <stdint.h>

#define FW_NAME "DIYRotator"
#define FW_VERSION "1.0.0"
#define SERIAL_PROTOCOL_VERSION 1

// ULN2003 inputs.
constexpr uint8_t PIN_IN1 = 2;
constexpr uint8_t PIN_IN2 = 3;
constexpr uint8_t PIN_IN3 = 4;
constexpr uint8_t PIN_IN4 = 5;

// QRE1113 home sensor (analog). High for half a turn, low for the other half.
constexpr uint8_t PIN_HOME = 1;
constexpr uint16_t HOME_HIGH_MV = 2000;  // above this the sensor reads high
constexpr uint16_t HOME_LOW_MV = 1000;   // below this it reads low
constexpr uint16_t HOME_EDGE_MV = 1500;  // the edge position is taken at this level

constexpr uint16_t HTTP_PORT = 80;  // Web site and Alpaca API
constexpr uint16_t ALPACA_DISCOVERY_PORT = 32227;

// ASCOM error numbers; also used by the serial protocol.
enum AscomError : int {
  ERR_NONE = 0,
  ERR_NOT_IMPLEMENTED = 0x400,
  ERR_INVALID_VALUE = 0x401,
  ERR_NOT_CONNECTED = 0x407,
  ERR_INVALID_OPERATION = 0x40B,
  ERR_ACTION_NOT_IMPLEMENTED = 0x40C,
};
