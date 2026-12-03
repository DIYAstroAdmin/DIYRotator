// WiFi (station with access point fallback), mDNS and Alpaca discovery.
#include <DNSServer.h>
#include <ESPmDNS.h>
#include <WiFi.h>
#include <WiFiUdp.h>

#include "interfaces.h"
#include "settings.h"
#include "util.h"

namespace network {
namespace {

constexpr uint32_t AP_FALLBACK_MS = 30000;  // offline this long: start the AP
constexpr uint32_t AP_LINGER_MS = 30000;    // online this long: stop the AP
constexpr uint32_t STA_RETRY_MS = 60000;    // while the AP is running

Settings cfg;  // network settings as they were at boot
volatile bool apOn = false;
bool mdnsOn = false;
bool wasOnline = false;
uint32_t stateSince = 0;  // when we last went online or offline
uint32_t lastRetry = 0;
DNSServer dns;
WiFiUDP udp;

bool haveStation() { return !cfg.wifiSsid.isEmpty(); }
String apName() { return String(FW_NAME) + "-" + deviceSuffix(); }

void connectStation() {
  WiFi.begin(cfg.wifiSsid.c_str(), cfg.wifiPass.isEmpty() ? nullptr : cfg.wifiPass.c_str());
}

void startAp() {
  // Constant reconnect attempts would hop channels and drop AP clients, so
  // while the AP is up service() retries only when nobody is using it.
  WiFi.setAutoReconnect(false);
  WiFi.mode(haveStation() ? WIFI_AP_STA : WIFI_AP);
  apOn = WiFi.softAP(apName().c_str(), cfg.apPass.c_str());
  if (apOn) dns.start(53, "*", WiFi.softAPIP());
  lastRetry = millis();
}

void stopAp() {
  dns.stop();
  WiFi.softAPdisconnect(true);
  WiFi.setAutoReconnect(true);
  apOn = false;
}

void answerDiscovery() {
  while (udp.parsePacket() > 0) {
    char buf[64];
    const int n = udp.read(buf, sizeof(buf) - 1);
    if (n <= 0) continue;
    buf[n] = '\0';
    if (strncmp(buf, "alpacadiscovery1", 16) != 0) continue;
    udp.beginPacket(udp.remoteIP(), udp.remotePort());
    udp.printf("{\"AlpacaPort\":%u}", (unsigned)HTTP_PORT);
    udp.endPacket();
  }
}

}  // namespace

void begin() {
  cfg = settings::get();
  WiFi.persistent(false);
  WiFi.setHostname(cfg.hostname.c_str());
  stateSince = millis();
  if (haveStation()) {
    WiFi.mode(WIFI_STA);
    WiFi.setAutoReconnect(true);
    connectStation();
  } else {
    startAp();
  }
  WiFi.setSleep(false);  // power saving adds latency to every request
  udp.begin(ALPACA_DISCOVERY_PORT);
}

void service() {
  const bool online = WiFi.status() == WL_CONNECTED;
  const uint32_t now = millis();
  if (online != wasOnline) {
    wasOnline = online;
    stateSince = now;
  }

  if (online) {
    if (apOn && now - stateSince > AP_LINGER_MS) stopAp();
  } else if (!apOn) {
    if (now - stateSince > AP_FALLBACK_MS) startAp();
  } else if (haveStation() && now - lastRetry > STA_RETRY_MS) {
    lastRetry = now;
    if (WiFi.softAPgetStationNum() == 0) connectStation();
  }

  if (!mdnsOn && (online || apOn) && MDNS.begin(cfg.hostname.c_str())) {
    mdnsOn = true;
    MDNS.addService("http", "tcp", HTTP_PORT);
    MDNS.addService("alpaca", "tcp", HTTP_PORT);
  }
  if (apOn) dns.processNextRequest();
  answerDiscovery();
}

String statusJson() {
  const bool online = WiFi.status() == WL_CONNECTED;
  String out = String("{\"connected\":") + jsonBool(online);
  out += ",\"ssid\":" + jsonString(cfg.wifiSsid);
  out += ",\"ip\":" + jsonString(online ? WiFi.localIP().toString() : String());
  out += ",\"rssi\":" + String(online ? (int)WiFi.RSSI() : 0);
  out += ",\"hostname\":" + jsonString(cfg.hostname + ".local");
  out += String(",\"ap\":") + jsonBool(apOn);
  out += ",\"apSsid\":" + jsonString(apName());
  out += ",\"apIp\":" + jsonString(apOn ? WiFi.softAPIP().toString() : String()) + "}";
  return out;
}

bool apActive() { return apOn; }

}  // namespace network
