# Stage 23.9 — ESP32-C3 restore on boot (1.8.9)

ESP8266 remains 1.8.2. C3 reuses the existing RestoreService and
versioned CRC32-protected /restore.bin in LittleFS. Default is disabled,
with a 5000 ms boot delay; up to 8 NEC 32-bit steps, per-step delays
0–5000 ms, total step delays <=8000 ms. Saving/configuring/clearing
never sends IR. Missing, invalid or unavailable storage never sends IR.
Unchanged records avoid unnecessary flash writes. The shared service
writes and verifies a temporary record before renaming; test replacement
of an existing record on the actual C3 LittleFS.

C3 starts its GPIO4 IR transmitter and mounts LittleFS, then executes the
enabled saved plan before calling WiFiService::begin, HTTP or MQTT.
The bounded loop yields between steps. No internet or broker required.
Reconnection does not trigger replay. This is the existing D1 behavior:
every firmware boot, including software restart or successful OTA,
replays an enabled plan. A controller reboot alone does not prove the
appliance reset its own state. Relative brightness commands can lead to
a different brightness; use a complete predictable sequence or disable
restore for maintenance. IR transmission is not appliance confirmation.

C3 advertises restore_plan and restore_admin. Existing server versions
with capability-based Restore on boot support need no changes. User-view
successful commands and sequences update the plan on the selected device;
settings are preserved and a disabled plan remains disabled. Local direct
IR controls and admin diagnostic tests do not update the plan.
Remote get/configure/clear/save use the existing protocol and queue.
OTA refuses to start with pending restore or busy boot restore;
local restore writes are rejected while browser/MQTT OTA is active.
No new credentials, routes on the server, database or FS partition changes.

The existing authenticated local editor is available at
http://192.168.50.157/settings/restore (actual controller IP if changed),
linked from Controller details. Uses the same settings password
and write header as the local MQTT/OTA settings. HTTP Basic is not
encrypted; use the trusted LAN. The shared page uses dark colors on C3.

## Hardware validation on 1.8.8 -> 1.8.9

1. Apply patch and Build esp32c3_stable in VS Code. Do not Upload
   Filesystem Image. Keep USB connected for Monitor and recovery.
2. Upload firmware.bin to the local server's C3 catalog as 1.8.9.
   Install using Fast MQTT OTA, no simultaneous production commands.
   Verify new_version_ping_verified, FS ready, MQTT connected.
3. In My remotes select ESP32-C3 explicitly. Run Turn on lights once;
   its successful sequence should report Boot plan saved; restore disabled.
   Diagnostics -> Restore on boot -> Refresh from controller:
   verify expected saved steps, disabled and boot wait 5000 ms.
4. Run another successful user command/sequence and check that the plan
   changes and is still disabled; test replacing an existing LittleFS record.
   Then run the desired full sequence again. Enable restore in Diagnostics
   and Save restore settings (no IR). Read it back after saving.
5. Restart the C3 via RST or USB power-cycle, keep the target appliance in
   view. Serial log should show RESTORE scheduled, network startup deferred,
   each IR sent, RESTORE complete, then Wi-Fi connection. Verify physical
   behavior and Last boot transmitted / correct count on Diagnostics.
6. Optionally repeat with router access blocked only for the C3, then
   restore its Wi-Fi access. Do not interrupt the existing D1 controller.
   A Wi-Fi/MQTT reconnect must not repeat the sequence.
7. Disable/clear the plan in server and verify no IR on the next reboot.
   Re-enable only if wanted. Confirm local editor and remote admin see
   the same plan. Keep USB recovery available for OTA.

## Host checks

Shared RestoreService C++ tests and D1 boot order tests passed.
Static C3 checks verify feature isolation, boot order and HTTP guards;
the local shared page compiles and script parses. C3 existing web and
fast OTA host tests pass; server restore/OTA tests pass. No real
PlatformIO toolchain was available here, so C3 full build, physical
LittleFS writes, authenticated local HTTP and IR behavior require
verification on the user's board. D1 MQTT preprocess branch is unchanged.
