// USB serial protocol for the ASCOM driver. See docs/serial-protocol.md.
#include <hal/usb_serial_jtag_ll.h>

#include "interfaces.h"
#include "rotator.h"
#include "settings.h"
#include "util.h"

namespace serial_api {
namespace {

constexpr size_t MAX_LINE = 160;

String line;
bool overflow = false;

void reply(const String &text) { Serial.print(text + "\n"); }
void replyOk(const String &text = "") { reply(text.isEmpty() ? "OK" : "OK " + text); }
void replyError(int code, const String &message) {
  reply("ERR " + String(code) + " " + message);
}
void replyResult(const Result &r) {
  if (r.ok()) {
    replyOk();
  } else {
    replyError(r.code, r.message);
  }
}

String degText(double v) { return String(v, 4); }
const char *bitText(bool b) { return b ? "1" : "0"; }

void angleCommand(const String &arg, Result (*action)(double)) {
  double v;
  if (parseDouble(arg, v)) {
    replyResult(action(v));
  } else {
    replyError(ERR_INVALID_VALUE, "Expected an angle in degrees");
  }
}

void setCommand(const String &arg) {
  const int space = arg.indexOf(' ');
  const String key = space < 0 ? arg : arg.substring(0, space);
  const String value = space < 0 ? String() : arg.substring(space + 1);
  CoreLock lock;
  Settings s = settings::get();
  Result r = settings::setField(s, key, value);
  if (r.ok()) r = rotator::applySettings(s);
  replyResult(r);
}

void execute(const String &input) {
  const int space = input.indexOf(' ');
  String cmd = space < 0 ? input : input.substring(0, space);
  const String arg = space < 0 ? String() : input.substring(space + 1);
  cmd.toUpperCase();

  if (cmd == "ID") {
    replyOk(String(FW_NAME) + "," + FW_VERSION + "," + SERIAL_PROTOCOL_VERSION + "," +
            deviceUniqueId());
  } else if (cmd == "STATUS") {
    const rotator::Status s = rotator::status();
    replyOk(String(bitText(s.moving)) + "," + degText(s.position) + "," + degText(s.mechanical) +
            "," + degText(s.target) + "," + bitText(s.reverse) + "," + bitText(s.positionKnown) + "," +
            bitText(s.storageOk));
  } else if (cmd == "POSITION") {
    replyOk(degText(rotator::status().position));
  } else if (cmd == "MECHANICAL") {
    replyOk(degText(rotator::status().mechanical));
  } else if (cmd == "TARGET") {
    replyOk(degText(rotator::status().target));
  } else if (cmd == "MOVING") {
    replyOk(bitText(rotator::status().moving));
  } else if (cmd == "STEPSIZE") {
    replyOk(String(rotator::status().stepSize, 6));
  } else if (cmd == "MOVE") {
    angleCommand(arg, rotator::move);
  } else if (cmd == "MOVEABS") {
    angleCommand(arg, rotator::moveAbsolute);
  } else if (cmd == "MOVEMECH") {
    angleCommand(arg, rotator::moveMechanical);
  } else if (cmd == "SYNC") {
    angleCommand(arg, rotator::sync);
  } else if (cmd == "HALT") {
    replyResult(rotator::halt());
  } else if (cmd == "REVERSE") {
    if (arg.isEmpty()) {
      replyOk(bitText(rotator::status().reverse));
    } else if (arg == "0" || arg == "1") {
      replyResult(rotator::setReverse(arg == "1"));
    } else {
      replyError(ERR_INVALID_VALUE, "Expected 0 or 1");
    }
  } else if (cmd == "SETHOME") {
    replyResult(rotator::setHome());
  } else if (cmd == "CONFIRMPOS") {
    replyResult(rotator::confirmPosition());
  } else if (cmd == "HOME") {
    replyResult(rotator::home());
  } else if (cmd == "HOMESTATUS") {
    const rotator::Status s = rotator::status();
    replyOk(String(bitText(s.homing)) + "," + bitText(s.sensorHigh) + "," + String(s.sensorMv) +
            "," + s.homeResult);
  } else if (cmd == "CONFIG") {
    replyOk(settings::toJson());
  } else if (cmd == "SET") {
    setCommand(arg);
  } else if (cmd == "NETWORK") {
    replyOk(network::statusJson());
  } else if (cmd == "RESTART") {
    replyResult(requestRestart());
  } else if (cmd == "FACTORYRESET") {
    if (arg != "CONFIRM") {
      replyError(ERR_INVALID_VALUE, "Use FACTORYRESET CONFIRM");
      return;
    }
    Result r = requestRestart();
    if (r.ok()) r = settings::factoryReset();
    replyResult(r);
  } else {
    replyError(ERR_NOT_IMPLEMENTED, "Unknown command");
  }
}

}  // namespace

void begin() {
  // Arduino has already started Serial, so its buffers must not be resized here.
  // The default 256-byte receive buffer holds a full command line.
  Serial.begin(115200);
  // Never stall for long when nothing on the PC is reading the port.
  Serial.setTxTimeoutMs(50);
  line.reserve(MAX_LINE);

  // If the PC wrote before Serial.begin() (e.g. a driver already connecting
  // while the board powers up), that packet sits in the 64-byte USB receive
  // FIFO, and begin() has just cleared its "packet received" interrupt. The
  // FIFO is then never read and the PC's writes time out until the next reset.
  // Discard the stale bytes so the endpoint accepts data again.
  static portMUX_TYPE mux = portMUX_INITIALIZER_UNLOCKED;
  uint8_t stale[64];
  portENTER_CRITICAL(&mux);
  while (usb_serial_jtag_ll_rxfifo_data_available()) {
    usb_serial_jtag_ll_read_rxfifo(stale, sizeof(stale));
  }
  portEXIT_CRITICAL(&mux);
}

void service() {
  while (Serial.available() > 0) {
    const int c = Serial.read();
    if (c < 0) return;
    if (c == '\r' || c == '\n') {
      if (overflow) {
        replyError(ERR_INVALID_VALUE, "Command too long");
      } else if (!line.isEmpty()) {
        execute(line);
      }
      line = "";
      overflow = false;
    } else if (line.length() >= MAX_LINE) {
      overflow = true;
    } else {
      line += (char)c;
    }
  }
}

}  // namespace serial_api
