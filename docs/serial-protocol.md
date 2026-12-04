# Serial protocol (version 1)

For the ASCOM driver. The protocol runs on the ESP32-C6's built-in USB port, which
appears in Windows as a COM port. Any baud rate works.

## Opening the port

**Set `DtrEnable = false` and `RtsEnable = false` before opening the port.** The C6's
USB hardware treats changes on these lines as reset and bootloader requests, so
other settings can restart the rotator or leave it in the bootloader.

The boot ROM prints text after a reset. To connect:

1. Open the port, send an empty line (`\n`), wait about 200 ms and discard any input.
2. Send `ID`. Read lines until one starts with `OK DIYRotator,`. If none arrives
   within 2 seconds, retry a few times, because the rotator may still be starting.
3. Check that the protocol version is 1.

## Format

- Commands are ASCII lines ending in `\n` (`\r\n` also works), up to 160 characters.
- Command names are not case-sensitive. One space separates a command from its argument.
- Every command gets exactly one reply line, ending in `\n`: `OK`, `OK <data>` or
  `ERR <code> <message>`. Empty lines get no reply. The firmware never sends anything
  else, except an `ERR` line if its motor timer fails during startup.
- Wait for each reply before sending the next command. Allow 2 seconds.
- Numbers use `.` as the decimal point, so use `CultureInfo.InvariantCulture`.
- Booleans are `0` and `1`, except in `SET` and JSON, which use `true` and `false`.

| Code | Meaning | ASCOM exception |
|---|---|---|
| 1024 | Unknown command | `NotImplementedException` |
| 1025 | Invalid or unreachable value | `InvalidValueException` |
| 1035 | Not allowed now, or flash write failed | `InvalidOperationException` |

## Commands

| Command | Reply data | ASCOM member |
|---|---|---|
| `ID` | `DIYRotator,<firmware>,<protocol>,<unique id>` | Connect |
| `STATUS` | `<moving>,<position>,<mechanical>,<target>,<reverse>,<position known>,<storage ok>` | Use for polling and `DeviceState` |
| `POSITION` | degrees | `Position` |
| `MECHANICAL` | degrees | `MechanicalPosition` |
| `TARGET` | degrees | `TargetPosition` |
| `MOVING` | `0` or `1` | `IsMoving` |
| `STEPSIZE` | degrees | `StepSize` |
| `MOVE <degrees>` | | `Move`: relative, more than -360 and less than 360 |
| `MOVEABS <degrees>` | | `MoveAbsolute`: 0 up to, but not including, 360 |
| `MOVEMECH <degrees>` | | `MoveMechanical`: same range |
| `SYNC <degrees>` | | `Sync`: same range |
| `HALT` | | `Halt` |
| `REVERSE` | `0` or `1` | `Reverse` (get) |
| `REVERSE <0 or 1>` | | `Reverse` (set) |
| `SETHOME` | | Make the current orientation physical zero |
| `CONFIRMPOS` | | Clear the "position unknown" warning |
| `HOME` | | Find home with the sensor, then go there |
| `HOMESTATUS` | `<homing>,<sensor high>,<sensor mV>,<last result>` | Result is empty if not homed since start-up, `OK`, or an error message |
| `CONFIG` | Settings as JSON, without passwords | |
| `SET <key> <value>` | | Change and save one setting |
| `NETWORK` | Network status as JSON | |
| `RESTART` | | Restart after 1 second |
| `FACTORYRESET CONFIRM` | | Reset settings (but not the position) and restart |

`CanReverse` is always true.

## Behaviour

- Move commands return immediately. `MOVING` is already `1` when the reply arrives,
  unless no movement is needed. Poll `MOVING` or `STATUS` until it is `0`.
- A new move during a move stops the motor smoothly, then goes to the new target.
  `MOVING` stays `1` throughout.
- `HALT` slows to a stop to avoid losing steps. At the default settings, this takes
  under a second. Keep polling `MOVING`.
- `SYNC`, `REVERSE` (when changing it), `SETHOME`, `CONFIRMPOS`, `HOME`, `SET`, `RESTART` and
  `FACTORYRESET` return error 1035 during a move.
- With cable limits on, a move may go the long way round. `MOVE 10` ends 10° away but
  may travel 350° in the other direction. Allow enough time for a full
  turn: about 45 seconds at the default speed and 5.5:1 ratio.
- If a limit makes an angle unreachable, the move returns error 1025.
- `HOME` returns immediately. `MOVING` stays `1` through the search and the move home.
  Moves return error 1035 while homing, and `HALT` cancels it. Check `HOMESTATUS`
  afterwards: the last field is `OK` on success. Homing ignores the cable limits, and
  can travel up to about 1.1 turns if the sensor fails.
- Changing Reverse changes `MechanicalPosition` (to 360° minus its old value), but
  leaves `Position` and the physical cable limits unchanged.
- Serial, Alpaca and the web site all control the same rotator. Closing the serial
  port does not stop a move.

## Settings

| Key | Value |
|---|---|
| `name` | 1 to 32 characters |
| `hostname` | 1 to 31 letters, digits and inner hyphens † |
| `wifiSsid` | Up to 32 characters, or empty to use only the access point † |
| `wifiPass` | Empty, or 8 to 63 characters (write-only) † |
| `apPass` | 8 to 63 characters (write-only) † |
| `stepsPerRev` | Half-steps per motor output shaft turn, 100 to 100000 |
| `gearRatio` | Motor turns per rotator turn, 0.1 to 1000 |
| `maxSpeed` | 50 to 1000 half-steps/s |
| `accel` | 50 to 5000 half-steps/s² |
| `backlash` | 0 to 5000 half-steps, and no more than 10° of rotator travel |
| `invert`, `hold`, `limits` | `true` or `false` |
| `fullSteps` | `true` or `false`: drive in full steps at half the resolution. Other step values stay in half-steps |
| `limitMin`, `limitMax` | -720 to 720 degrees from home, at least 1° apart |
| `homeOffset` | -360 to 360: physical angle of the sensor edge from home |
| `homeAtStart` | `true` or `false`: home at power-up, or at start-up if the position is unknown |

† Takes effect after `RESTART`. Text lengths are in bytes. `SET` keeps spaces in values,
so `SET wifiSsid My Network` works. To clear a value, leave it out: `SET wifiPass`.

Each `SET` is checked on its own. When changing both limits, choose an order that
keeps `limitMax` above `limitMin`.
