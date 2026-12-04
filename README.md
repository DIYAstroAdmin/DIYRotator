# DIY Rotator

Firmware for a camera rotator using a Waveshare ESP32-C6-Zero, a ULN2003 driver and a
28BYJ-48 stepper motor. You can control it through:

- **USB serial**, for an ASCOM driver: see [docs/serial-protocol.md](docs/serial-protocol.md)
- **ASCOM Alpaca** (IRotatorV4) over WiFi, with automatic discovery
- **A web site** for control and settings

All three work at the same time.

## Wiring

| ESP32-C6-Zero | ULN2003 |
|---|---|
| GPIO2 | IN1 |
| GPIO3 | IN2 |
| GPIO4 | IN3 |
| GPIO5 | IN4 |
| GND | GND (−) |

The QRE1113 home sensor's analog output goes to GPIO1. It should read above 2 V for
half a turn and below 1 V for the other half.

Use a 5 V supply that can power the motor as well as the board, and connect all the
grounds. Don't power the motor from the 3V3 pin. GPIO4 and GPIO5 are also boot
strapping pins, but they don't select the boot mode. Don't add pull-up resistors to them.

## Build and upload

```
pio run -t upload
```

The first build downloads the toolchain into `.pio-core/` in this folder. The ESP32-C6
needs a newer ESP32 platform than many existing projects use. Keeping it here stops
PlatformIO from upgrading those projects. See the comments in `platformio.ini`.

If the upload can't connect, hold BOOT, press and release RESET, release BOOT, then
try again.

## First-time setup

1. Join the WiFi network `DIYRotator-XXXX`. The password is `diyrotator`.
2. Open `http://192.168.4.1/`, enter your WiFi details, change the access point
   password, and choose **Save and restart**.
3. Reconnect to your own network and open `http://diyrotator.local/`.
4. Check that **Gear ratio** is 5.5, the default for the 5.5:1 belt drive. This is the
   number of motor output shaft turns per rotator turn (rotator pulley teeth ÷ motor
   pulley teeth).
5. Move +10° and check the angle and direction. If the direction is wrong for your
   gearing, use **Invert motor direction**. **Reverse** is the ASCOM setting, which
   imaging software may change.
6. Untwist the cables and choose **Set home here**.

You can also set up WiFi over USB: send `SET wifiSsid <name>`, `SET wifiPass <password>`
and then `RESTART`.

The access point starts if WiFi is unavailable for 30 seconds, and turns off 30 seconds
after it reconnects. For use without a router, leave the WiFi network name blank.
Alpaca also works over the access point.

## Cable limits

The rotator counts full turns, so its travel limits also limit cable twist. The default
limits of ±180° from home reach every angle, but a small move across 180° goes the long
way round. Turn limits off only if nothing can wind up.

Backlash compensation may overshoot a limit by the backlash amount, up to 10°.

## Home sensor

**Auto home** finds the point where the sensor changes from high to low as the cable
angle increases. It always approaches that edge in the same direction, after a run-up
that takes up the backlash. Then it sets the position from the edge and moves to home
(0°). If the sensor reads low, it first turns back until it reads high. It ignores the
cable limits while searching, so it assumes the cables are within half a turn of home.

- **Sensor edge (° from home):** to calibrate it, set it to 0 and auto home, which
  stops at the edge. Then move until the cables are untwisted, read **Cable angle from
  home**, and enter that angle with its sign reversed. Auto home again to apply it.
  If the sensor's high-to-low edge is the other way round on your disc, add 180.
- **Auto home at power-up:** also runs at any start-up when the position is unknown.
- The web page shows the sensor level and voltage, and the result of the last auto home.
- The firmware has no OTA updates, so its single app partition has 2.5 MB of space.

The rotator also saves its position after each move, so:

- It can't detect stalls or movement by hand. If either happens, use auto home, or
  untwist the cables and set home again.
- After a reset during a move, it normally recovers its position. If power is lost
  during a move, it can't, and shows a warning. Moves still work, but the cable limits
  may be wrong, so check the cables before moving.

## Tuning

- **Half-steps per turn:** the default of 4075.7728 suits the common 63.68:1 gearbox.
  Some motors are exactly 64:1, so use 4096 for those. To check, compare a large move
  with the rotation measured by plate solving.
- **Speed:** if the motor stalls or skips, lower the speed first, then the acceleration.
  At the default speed and 5.5:1 ratio, a full rotator turn takes about 45 seconds.
- **Backlash:** these gearboxes have a lot of it, though the belt ratio reduces its
  effect at the camera by 5.5 times. Measure it by plate solving after
  approaching the same angle from each side, convert it to half-steps and round up.
- **Full steps:** drives two coils at a time for more torque, at half the resolution
  (about 0.03° at the default 5.5:1 ratio). Speeds, acceleration and backlash stay in
  half-steps, so they need no change.
- **Keep motor powered when idle:** this adds heat near the camera, so use it only if
  the load slips.

## Alpaca

The API and web site use port 80, and discovery uses UDP port 32227. All Alpaca clients
share one connected state, so when one disconnects, the others are disconnected too.
Disconnecting doesn't stop a move. `DeviceState` leaves out `TimeStamp` because the
board has no clock.

Where the Alpaca documentation and ASCOM's ConformU checker disagree, the firmware
follows ConformU. For example, PUT parameter names are case-sensitive.

Alpaca has no security, and the web site has no login. Use the rotator only on a
trusted network, and don't expose it to the internet.

## Tests

The angle and cable-limit calculations have tests that run on a PC. From a Visual
Studio developer command prompt:

```
cl /EHsc /I include test\host\test_angles.cpp && test_angles.exe
```
