# 23.12.1: ESP32-C3 stability hotfix (1.9.2)

## Scope

Reported on the same USB power adapter: 1.9.1 intermittently resets after
IR commands; reverting to 1.8.9 restores stable operation, including boot
restore and repeated IR commands. The exact reset trigger is not established.

This narrow hotfix restores the 1.8.9 MQTT command handling and reply path
byte-for-byte (normalized line endings) and retains its local IR web handler.
The per-command history fields protocol, bits and code added in 1.9.0
are removed from successful send_ir acknowledgements. The command origin
already knows the submitted NEC code and can record its correlated reply.

Retained device info still includes reset_reason (rr on ESP8266) and the
immutable boot_restore result; the local C3 status and boot serial log still
show reset_reason. There are no new per-command diagnostic writes and no
change to the saved restore file format or OTA transfer implementation.

Existing server 23.12 remains compatible: it records confirmed ON/OFF
commands it sends, availability, timeouts, and boot diagnostics. A second
server connected to the same broker can no longer determine the NEC code
from another server's compact acknowledgement. Local IR transmission is
not evidence of the appliance's actual state. Firmware history and remote
restart are intentionally not included in this hotfix.

## Build and verify

Apply this source overlay at the controller repository root. Build
`esp32c3_stable`; the firmware version must be 1.9.2 and C3 stage 23.12.1.
Do not upload LittleFS or erase flash. Keep the working 1.8.9 firmware BIN
and USB recovery available. Use the known stable power source for OTA first.
No server deployment is required. Leave the D1 hardware on its existing
firmware; this shared-source change has not been tested on that board.

1. Check confirmed OTA, reboot and the new version.
2. Test repeated individual ON/OFF, modes, brightness and both programs.
3. Switch to the original adapter and repeat the same test.
4. Power-cycle with the desired saved plan, confirm restore works.
5. Observe history, uptime, and reset reason for at least 20–30 minutes.
6. If resets recur, return to 1.8.9 and isolate the remaining startup
   telemetry fields individually; do not keep flashing on unstable power.

Host checks: MQTT isolation/capabilities/restore ordering; exact 1.8.9
command source comparison; restore service unit tests; ESP32/ESP8266 reset
reason mapping tests. Actual PlatformIO builds and physical tests are
still required.
