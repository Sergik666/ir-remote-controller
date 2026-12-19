# Restore on boot (20.0)

The controller restores a locally stored NEC 32-bit plan at power-up.
With server 19.2, normal user-view buttons and successful sequences update
this plan via MQTT. The enable flag and boot delay are
preserved; saving a plan never sends IR. Diagnostics, admin live tests,
direct local IR commands and incomplete sequences do not update the plan.

One plan is stored per controller, not per appliance. Relative commands
such as Brightness down alone are not a complete state; use a full sequence
for a predictable result after a power outage affecting the appliance.
The server sends a separate save only after all IR acknowledgements succeed.
A power loss or lost acknowledgment between IR and saving can leave the
previous plan stored; inspect the user-view feedback. No automatic retries.

## Server administration (20.0)

Firmware 1.3.0 advertises `restore_admin: true` in device info. The server
administrator can read the live plan, enable/disable restore, set the boot
wait and clear the plan in Device diagnostics. Settings changes do not
transmit IR or change the last boot record. Configure preserves the latest
saved steps; clear disables restore and removes all steps while preserving
the configured boot wait. User commands can subsequently populate a new
disabled plan. Enable only when at least one step is stored.

MQTT command topic remains the existing device command topic (QoS 1,
not retained). Actions: `get_restore` (request ID only), `configure_restore`
(request ID, boolean enabled, integer boot_delay_ms), and `clear_restore`
(request ID only). Successful replies use the same action and include the
current snapshot: enabled, boot_delay_ms, compact steps (8 hex digits code
+ 4 hex digits delay per step), storage_ready, file_status, boot_status,
steps_sent, boot_steps. The final two counters describe the last boot,
not the current plan. Request IDs are correlated as before. Admin writes
share the bounded recent-ID cache with other commands. No automatic retries.
The response buffer is 416 bytes, compatible with the existing 512-byte
MQTT client buffer for the supported topic and request ID lengths.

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
RESTORE network startup deferred
RESTORE IR sent 1/4: NEC 00FFA25D
RESTORE IR sent 2/4: NEC 00FF7A85
RESTORE IR sent 3/4: NEC 00FF10EF
RESTORE IR sent 4/4: NEC 00FF10EF
RESTORE complete
Connecting to WiFi: ...
```

4. Check that the boot sequence is not repeated when MQTT or Wi-Fi reconnects.
5. For a stronger offline test, temporarily deny Wi-Fi access only to this
   controller if your router supports per-client blocking; no need to restart
   the router. Power-cycle the controller and verify the serial log and
   garland. Restore its Wi-Fi access afterward. If that setting is not
   available, defer the offline test until a safe opportunity.
6. Test an OFF plan by configuring one step FFE21D, wait 0, and cycling
   power. After tests, use the server user view to synchronize the desired plan.
   Disable restore locally or in server diagnostics if automatic replay is not wanted.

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

The state machine runs once in setup(), before network startup. Firmware
relies on Arduino ESP8266 core 3.x default Wi-Fi-off-at-boot behavior (do
not enable legacy Wi-Fi auto-start), and does not change the radio mode
before normal WiFiService startup. It mounts LittleFS, loads the plan,
then services the restore state machine with a
1 ms yielding delay between calls. Each step wait starts at the end of the
previous transmission. Only after restoration finishes are Wi-Fi, HTTP,
NTP and MQTT started. If the plan is missing, invalid or disabled, startup
continues without the restore delay. The configured delay is unchanged.
The local web interface is unavailable during restore (up to 30 seconds
boot wait + 8 seconds total step waits + IR transmission time).
No network connection is a prerequisite for the boot plan.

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

g++ -std=c++11 -Wall -Wextra -Werror -Itools/restore_test/boot_stubs -Itools/restore_test/stubs -Iinclude tools/restore_test/test_boot_order.cpp src/main.cpp src/services/restore_service.cpp -o /tmp/ir-boot-test
/tmp/ir-boot-test
```

These exercise the real restore service and firmware setup order with simulated clock, flash, IR and network services.
They do not test physical hardware, LittleFS power-failure behavior or the
ESP8266 network stack. PlatformIO build and board tests remain required.
