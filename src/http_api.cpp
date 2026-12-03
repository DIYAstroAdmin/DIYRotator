// HTTP server: ASCOM Alpaca (device and management APIs) plus the web site.
//
// Where the published Alpaca text and ASCOM's ConformU checker disagree, this
// follows ConformU: GET parameter names are case-insensitive, PUT parameter
// names are case-sensitive, and malformed values give HTTP 400.
//
// Arduino.h must come first: from core 4.0, esp_http_server.h pulls in lwIP's
// inet.h, which defines INADDR_NONE as a macro and breaks IPAddress.h.
#include <Arduino.h>
#include <esp_http_server.h>

#include <atomic>
#include <utility>
#include <vector>

#include "interfaces.h"
#include "rotator.h"
#include "settings.h"
#include "util.h"
#include "web_page.h"

namespace http_api {
namespace {

constexpr size_t MAX_BODY = 2048;

std::atomic<uint32_t> serverTransaction{0};
// Alpaca connection state, shared by all Alpaca clients.
std::atomic<bool> connected{false};

using Params = std::vector<std::pair<String, String>>;

// ---------------------------------------------------------------- requests

String urlDecode(const String &in) {
  String out;
  out.reserve(in.length());
  for (size_t i = 0; i < in.length(); i++) {
    if (in[i] == '+') {
      out += ' ';
    } else if (in[i] == '%' && i + 2 < in.length() && isxdigit((uint8_t)in[i + 1]) &&
               isxdigit((uint8_t)in[i + 2])) {
      const char hex[3] = {in[i + 1], in[i + 2], 0};
      out += (char)strtol(hex, nullptr, 16);
      i += 2;
    } else {
      out += in[i];
    }
  }
  return out;
}

Params parseParams(const String &text) {
  Params params;
  int from = 0;
  while (from < (int)text.length()) {
    int amp = text.indexOf('&', from);
    if (amp < 0) amp = text.length();
    const String pair = text.substring(from, amp);
    const int eq = pair.indexOf('=');
    if (eq > 0) {
      params.emplace_back(urlDecode(pair.substring(0, eq)), urlDecode(pair.substring(eq + 1)));
    }
    from = amp + 1;
  }
  return params;
}

struct Request {
  httpd_req_t *raw;
  bool get;
  String path;
  Params params;

  bool param(const char *name, String &value) const {
    for (const auto &p : params) {
      if (get ? p.first.equalsIgnoreCase(name) : p.first == name) {
        value = p.second;
        return true;
      }
    }
    return false;
  }
};

// --------------------------------------------------------------- responses

esp_err_t send(httpd_req_t *req, const char *status, const char *type, const String &body) {
  httpd_resp_set_status(req, status);
  httpd_resp_set_type(req, type);
  httpd_resp_set_hdr(req, "Cache-Control", "no-store");
  return httpd_resp_send(req, body.c_str(), body.length());
}

esp_err_t sendJson(httpd_req_t *req, const String &body) {
  return send(req, "200 OK", "application/json", body);
}

esp_err_t badRequest(httpd_req_t *req, const String &message) {
  return send(req, "400 Bad Request", "text/plain", message);
}

// Alpaca reply. `value` is ready-made JSON, or empty for methods.
esp_err_t alpacaReply(const Request &rq, const Result &result, const String &value = "") {
  String text;
  uint32_t clientTransaction = 0;
  if (rq.param("ClientTransactionID", text)) parseUint32(text, clientTransaction);

  String body = "{";
  if (result.ok() && !value.isEmpty()) body += "\"Value\":" + value + ",";
  body += "\"ClientTransactionID\":" + String(clientTransaction);
  body += ",\"ServerTransactionID\":" + String(++serverTransaction);
  body += ",\"ErrorNumber\":" + String(result.code);
  body += ",\"ErrorMessage\":" + jsonString(result.message) + "}";
  return sendJson(rq.raw, body);
}

esp_err_t alpacaValue(const Request &rq, const String &value) {
  return alpacaReply(rq, {}, value);
}

// ------------------------------------------------------------ Alpaca device

const Result NOT_CONNECTED = {ERR_NOT_CONNECTED, "The rotator is not connected"};

esp_err_t alpacaGet(const Request &rq, const String &method) {
  if (method == "connected") return alpacaValue(rq, jsonBool(connected));
  if (method == "connecting") return alpacaValue(rq, "false");
  if (method == "description") {
    return alpacaValue(rq, jsonString("DIY camera rotator (ESP32-C6, 28BYJ-48)"));
  }
  if (method == "driverinfo") {
    return alpacaValue(rq, jsonString(FW_NAME " firmware " FW_VERSION ", native Alpaca device"));
  }
  // ASCOM requires exactly major.minor here.
  if (method == "driverversion") {
    const String version = FW_VERSION;
    return alpacaValue(rq, jsonString(version.substring(0, version.lastIndexOf('.'))));
  }
  if (method == "interfaceversion") return alpacaValue(rq, "4");
  if (method == "name") return alpacaValue(rq, jsonString(settings::get().name));
  if (method == "supportedactions") return alpacaValue(rq, "[]");

  const rotator::Status s = rotator::status();
  String value;
  if (method == "canreverse") {
    value = "true";
  } else if (method == "ismoving") {
    value = jsonBool(s.moving);
  } else if (method == "mechanicalposition") {
    value = String(s.mechanical, 4);
  } else if (method == "position") {
    value = String(s.position, 4);
  } else if (method == "targetposition") {
    value = String(s.target, 4);
  } else if (method == "reverse") {
    value = jsonBool(s.reverse);
  } else if (method == "stepsize") {
    value = String(s.stepSize, 6);
  } else if (method == "devicestate") {
    // TimeStamp is only required if known, and there is no real-time clock.
    value = String("[{\"Name\":\"IsMoving\",\"Value\":") + jsonBool(s.moving) +
            "},{\"Name\":\"MechanicalPosition\",\"Value\":" + String(s.mechanical, 4) +
            "},{\"Name\":\"Position\",\"Value\":" + String(s.position, 4) + "}]";
  } else {
    return badRequest(rq.raw, "Unknown rotator property: " + method);
  }
  return connected ? alpacaValue(rq, value) : alpacaReply(rq, NOT_CONNECTED);
}

esp_err_t alpacaPut(const Request &rq, const String &method) {
  String text;

  if (method == "connected") {
    bool value;
    if (!rq.param("Connected", text) || !parseBool(text, value)) {
      return badRequest(rq.raw, "Connected must be True or False");
    }
    connected = value;
    return alpacaReply(rq, {});
  }
  // Connecting is instantaneous. Disconnecting deliberately leaves any move
  // running, as another client may have started it.
  if (method == "connect" || method == "disconnect") {
    connected = method == "connect";
    return alpacaReply(rq, {});
  }
  if (method == "action") {
    String parameters;
    if (!rq.param("Action", text) || !rq.param("Parameters", parameters)) {
      return badRequest(rq.raw, "Action and Parameters are required");
    }
    return alpacaReply(rq, {ERR_ACTION_NOT_IMPLEMENTED, "No actions are supported"});
  }
  if (method == "commandblind" || method == "commandbool" || method == "commandstring") {
    String rawFlag;
    if (!rq.param("Command", text) || !rq.param("Raw", rawFlag)) {
      return badRequest(rq.raw, "Command and Raw are required");
    }
    return alpacaReply(rq, {ERR_NOT_IMPLEMENTED, method + " is not implemented"});
  }

  if (method == "halt") return alpacaReply(rq, connected ? rotator::halt() : NOT_CONNECTED);

  if (method == "reverse") {
    bool value;
    if (!rq.param("Reverse", text) || !parseBool(text, value)) {
      return badRequest(rq.raw, "Reverse must be True or False");
    }
    return alpacaReply(rq, connected ? rotator::setReverse(value) : NOT_CONNECTED);
  }

  Result (*action)(double) = nullptr;
  if (method == "move") action = rotator::move;
  if (method == "moveabsolute") action = rotator::moveAbsolute;
  if (method == "movemechanical") action = rotator::moveMechanical;
  if (method == "sync") action = rotator::sync;
  if (!action) return badRequest(rq.raw, "Unknown rotator method: " + method);

  double value;
  if (!rq.param("Position", text) || !parseDouble(text, value)) {
    return badRequest(rq.raw, "Position must be a number");
  }
  return alpacaReply(rq, connected ? action(value) : NOT_CONNECTED);
}

esp_err_t handleManagement(const Request &rq) {
  if (rq.path == "/management/apiversions") return alpacaValue(rq, "[1]");
  if (rq.path == "/management/v1/description") {
    return alpacaValue(rq, "{\"ServerName\":" + jsonString(settings::get().name) +
                               ",\"Manufacturer\":\"DIY\",\"ManufacturerVersion\":" +
                               jsonString(FW_VERSION) + ",\"Location\":\"\"}");
  }
  if (rq.path == "/management/v1/configureddevices") {
    return alpacaValue(rq, "[{\"DeviceName\":" + jsonString(settings::get().name) +
                               ",\"DeviceType\":\"Rotator\",\"DeviceNumber\":0,\"UniqueID\":" +
                               jsonString(deviceUniqueId()) + "}]");
  }
  return badRequest(rq.raw, "Unknown management request");
}

// ----------------------------------------------------------------- web site

esp_err_t webReply(const Request &rq, const Result &r) {
  return r.ok() ? sendJson(rq.raw, "{\"ok\":true}") : badRequest(rq.raw, r.message);
}

esp_err_t handleAction(const Request &rq) {
  String cmd, text;
  rq.param("cmd", cmd);
  rq.param("value", text);

  if (cmd == "halt") return webReply(rq, rotator::halt());
  if (cmd == "sethome") return webReply(rq, rotator::setHome());
  if (cmd == "confirm") return webReply(rq, rotator::confirmPosition());
  if (cmd == "home") return webReply(rq, rotator::home());
  if (cmd == "restart") return webReply(rq, requestRestart());
  if (cmd == "reverse") {
    bool value;
    if (!parseBool(text, value)) return badRequest(rq.raw, "Expected true or false");
    return webReply(rq, rotator::setReverse(value));
  }

  Result (*action)(double) = nullptr;
  if (cmd == "move") action = rotator::move;
  if (cmd == "moveabs") action = rotator::moveAbsolute;
  if (cmd == "movemech") action = rotator::moveMechanical;
  if (cmd == "sync") action = rotator::sync;
  double value;
  if (!action) return badRequest(rq.raw, "Unknown action");
  if (!parseDouble(text, value)) return badRequest(rq.raw, "Enter an angle in degrees");
  return webReply(rq, action(value));
}

esp_err_t handleWeb(const Request &rq) {
  if (rq.get && rq.path == "/web/status") {
    return sendJson(rq.raw, "{\"version\":\"" FW_VERSION "\",\"rotator\":" +
                                rotator::statusJson() +
                                ",\"network\":" + network::statusJson() + "}");
  }
  if (rq.get && rq.path == "/web/settings") return sendJson(rq.raw, settings::toJson());
  if (rq.get) return badRequest(rq.raw, "Unknown request");

  // Browsers cannot add a custom header to a cross-site request without
  // permission, so this stops other web sites from driving the rotator.
  if (httpd_req_get_hdr_value_len(rq.raw, "X-DIYRotator") == 0) {
    return send(rq.raw, "403 Forbidden", "text/plain", "Missing X-DIYRotator header");
  }
  if (rq.path == "/web/action") return handleAction(rq);
  if (rq.path == "/web/settings") {
    CoreLock lock;
    Settings s = settings::get();
    Result r;
    for (const auto &p : rq.params) {
      r = settings::setField(s, p.first, p.second);
      if (!r.ok()) return webReply(rq, r);
    }
    return webReply(rq, rotator::applySettings(s));
  }
  return badRequest(rq.raw, "Unknown request");
}

// --------------------------------------------------------------- dispatcher

esp_err_t dispatch(const Request &rq) {
  if (rq.path.startsWith("/api/")) {
    const String prefix = "/api/v1/rotator/0/";
    if (!rq.path.startsWith(prefix)) return badRequest(rq.raw, "Unknown device or API version");
    const String method = rq.path.substring(prefix.length());
    if (rq.get) return alpacaGet(rq, method);
    if (rq.raw->method == HTTP_PUT) return alpacaPut(rq, method);
    return badRequest(rq.raw, "Use GET or PUT");
  }
  if (rq.path.startsWith("/web/")) return handleWeb(rq);
  if (!rq.get) return badRequest(rq.raw, "Unknown request");
  if (rq.path.startsWith("/management/")) return handleManagement(rq);
  if (rq.path == "/" || rq.path == "/setup" || rq.path == "/setup/v1/rotator/0/setup") {
    httpd_resp_set_type(rq.raw, "text/html; charset=utf-8");
    httpd_resp_set_hdr(rq.raw, "Cache-Control", "no-cache");
    return httpd_resp_send(rq.raw, WEB_PAGE, HTTPD_RESP_USE_STRLEN);
  }
  if (network::apActive()) {
    // Captive portal: bring phones and laptops to the setup page.
    httpd_resp_set_hdr(rq.raw, "Location", "/");
    return send(rq.raw, "302 Found", "text/plain", "");
  }
  return send(rq.raw, "404 Not Found", "text/plain", "Not found");
}

esp_err_t handler(httpd_req_t *req) {
  Request rq;
  rq.raw = req;
  rq.get = req->method == HTTP_GET;

  const String uri = req->uri;
  const int query = uri.indexOf('?');
  rq.path = query < 0 ? uri : uri.substring(0, query);

  if (rq.get) {
    if (query >= 0) rq.params = parseParams(uri.substring(query + 1));
  } else {
    if (req->content_len > MAX_BODY) {
      send(req, "413 Payload Too Large", "text/plain", "Request too large");
      return ESP_FAIL;  // close the connection rather than read the body
    }
    std::vector<char> body(req->content_len + 1, '\0');
    size_t received = 0;
    while (received < req->content_len) {
      const int n = httpd_req_recv(req, body.data() + received, req->content_len - received);
      if (n <= 0) return ESP_FAIL;
      received += n;
    }
    rq.params = parseParams(String(body.data()));
  }
  return dispatch(rq);
}

}  // namespace

bool begin() {
  httpd_config_t config = HTTPD_DEFAULT_CONFIG();
  config.server_port = HTTP_PORT;
  config.stack_size = 8192;
  config.lru_purge_enable = true;  // idle browser connections must not lock out clients
  config.uri_match_fn = httpd_uri_match_wildcard;

  httpd_handle_t server = nullptr;
  if (httpd_start(&server, &config) != ESP_OK) return false;
  for (httpd_method_t method : {HTTP_GET, HTTP_PUT, HTTP_POST}) {
    httpd_uri_t route = {};
    route.uri = "/*";
    route.method = method;
    route.handler = handler;
    if (httpd_register_uri_handler(server, &route) != ESP_OK) return false;
  }
  return true;
}

}  // namespace http_api
