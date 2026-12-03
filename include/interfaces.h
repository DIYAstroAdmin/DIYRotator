#pragma once
#include <Arduino.h>

namespace serial_api {
void begin();
void service();
}  // namespace serial_api

namespace http_api {
bool begin();  // web site and Alpaca API
}

namespace network {
void begin();
void service();
String statusJson();
bool apActive();
}  // namespace network
