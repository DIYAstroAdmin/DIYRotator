// DIY camera rotator: Waveshare ESP32-C6-Zero + ULN2003 + 28BYJ-48.
#include <Arduino.h>
#include <esp_log.h>

#include "interfaces.h"
#include "rotator.h"
#include "settings.h"
#include "util.h"

// The motor and USB serial have their own tasks, so slow WiFi or HTTP activity
// never delays them.
static void motionTask(void *) {
  for (;;) {
    rotator::service();
    vTaskDelay(pdMS_TO_TICKS(5));
  }
}

static void serialTask(void *) {
  for (;;) {
    serial_api::service();
    vTaskDelay(pdMS_TO_TICKS(2));
  }
}

void setup() {
  esp_log_level_set("*", ESP_LOG_NONE);  // the USB port carries the protocol
  serial_api::begin();  // first, so USB receive is serviced as early as possible
  settings::begin();
  const bool motorOk = rotator::begin();
  if (!motorOk) {
    // Without the step timer nothing useful can be done: report and retry.
    Serial.print("ERR 1035 Step timer failed to start\n");
    delay(2000);
    ESP.restart();
  }

  xTaskCreate(motionTask, "motion", 6144, nullptr, 4, nullptr);
  xTaskCreate(serialTask, "serial", 8192, nullptr, 3, nullptr);

  network::begin();
  http_api::begin();
}

void loop() {
  network::service();
  if (restartDue()) ESP.restart();
  delay(10);
}
