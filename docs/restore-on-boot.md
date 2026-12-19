# Restore on boot (19.1)

This is the first firmware-only stage. It restores an explicitly configured
NEC 32-bit plan at power-up. The current cloud protocol is unchanged:
normal IR commands, cloud sequences and diagnostics do **not** save or
update the boot plan yet. Automatic last-action synchronization is a later
stage. Do not leave an ON plan enabled if you need a later ordinary OFF to
be remembered automatically.

## Local configuration

After uploading the firmware (not a filesystem image), open:

```
http://192.168.50.9/settings/restore
```

Use the same administrator password as the existing MQTT settings. The
existing HTTP settings page links to Restore on boot. Only use this
interface on your trusted LAN (HTTP Basic authentication is not encrypted).

A new device or one with no restore file has restore disabled. Load lights
example populates these steps without enabling or sending them:

| Step | NEC hex | Wait before (ms) |
|---|---|---:|
| ON | FFA25D | 0 |
| Mode 8 | FF7A85 | 500 |
| Brightness down | FF10EF | 500 |
| Brightness down | FF10EF | 500 |

Enable restore, then Save boot plan. Saving never sends an IR signal.
An unchanged plan does not write flash again. Boot delay defaults to 5000 ms
and is configurable between 1000 and 30000 ms. Each plan has at most 8 steps,
each waits 0–5000 ms before transmission, with total step waits <=8000 ms.

The Last boot card reports the previous boot result, not a test of unsaved
edits. "transmitted" means all IR signals were sent, not physical confirmation.

## Validation on hardware

1. Build and upload with the existing PlatformIO environment d1. Keep your
   own Wi-Fi and settings authentication headers. Do not use Upload Filesystem
   Image or erase flash; that may remove existing configuration.
2. Open the page and save the example plan with restore enabled.
3. Power-cycle the Wemos (and, for matching real outage behavior, the
   garland). Observe the actual appliance and the serial log; opening the
   serial port itself may reset some boards. Example log:

```
RESTORE scheduled: 4 steps, boot wait=5000 ms
RESTORE IR sent 1/4: NEC 00FFA25D
RESTORE IR sent 2/4: NEC 00FF7A85
RESTORE IR sent 3/4: NEC 00FF10EF
RESTORE IR sent 4/4: NEC 00FF10EF
RESTORE complete
```

4. Check that the boot sequence is not repeated when MQTT or Wi-Fi reconnects.
5. For a stronger offline test, temporarily deny Wi-Fi access only to this
   controller if your router supports per-client blocking; no need to restart
   the router. Power-cycle the controller and verify the serial log and
   garland. Restore its Wi-Fi access afterward. If that setting is not
   available, defer the offline test until a safe opportunity.
6. Test an OFF plan by configuring one step FFE21D, wait 0, and cycling
   power. Disable restore and save after tests unless the saved fixed plan
   is explicitly desired at every boot.

A controller-only reboot does not guarantee the garland itself reset its
brightness, so relative brightness commands can produce a different final
level than after an outage affecting both devices.

## Implementation

The 62-byte versioned record /restore.bin has magic, fixed little-endian
fields and CRC32. It is kept separate from /config.json. The service compares
canonical content, writes /restore.tmp, verifies the readback, then
atomically renames using LittleFS without deleting the previous record first.
A missing, unavailable or corrupt file never causes IR execution. A leftover
temporary file is not treated as committed.

The state machine runs once after boot. It schedules with millis() and
sends one IR step per main loop; the next wait starts at the end of the
previous transmission. Wi-Fi and HTTP still run during the waits; MQTT
connection/command processing is deferred until restore completes to prevent
TLS blocking or incoming IR interleaving. HTTP IR commands and restore
settings writes receive 409 while restoration is pending/running. HTTP is
synchronous as before, so slow local HTTP requests can extend a wait. No
network connection is a prerequisite for the boot plan.

Local HTTP routes (existing Basic authentication, POST also requires
X-Settings-Request: 1 and application/json):

- GET /api/settings/restore: plan + boot/status counters.
- POST /api/settings/restore: enabled, boot_delay_ms, steps (code as 1–8
  hex digits without prefix, delay_ms integer); saves for next boot only.

Example request body:

```json
{"enabled":true,"boot_delay_ms":5000,"steps":[{"code":"FFA25D","delay_ms":0},{"code":"FF7A85","delay_ms":500},{"code":"FF10EF","delay_ms":500},{"code":"FF10EF","delay_ms":500}]}
```

## Host-side regression tests

```sh
g++ -std=c++11 -Wall -Wextra -Werror -Itools/restore_test/stubs -Iinclude tools/restore_test/test_restore.cpp src/services/restore_service.cpp -o /tmp/ir-restore-test
/tmp/ir-restore-test
```

These exercise the real restore service with simulated clock, flash and IR.
They do not test physical hardware, LittleFS power-failure behavior or the
ESP8266 network stack. PlatformIO build and board tests remain required.
