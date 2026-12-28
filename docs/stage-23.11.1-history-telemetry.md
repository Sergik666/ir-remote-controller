# Stage 23.11.1 — History telemetry (firmware 1.9.0)

Optional companion to server stage 23.11. Apply over controller stage 23.9.
Build **esp32c3_stable** for ESP32-C3 SuperMini and **d1** for Wemos D1 R1
(check the existing PlatformIO environment name before building). Select the
matching firmware target in the server firmware catalog. Update through the
existing OTA flow. No LittleFS upload or format is necessary. Keep the USB
recovery option available, preserve configuration and restore.bin.

Changes:
- device info includes boot_restore.status, sent, total and optional power.
- power reflects the last known Christmas lights NEC ON/OFF command actually
  transmitted by RestoreService during this boot. Saving/clearing a new plan
  does not alter the recorded boot outcome.
- send_ir ACK includes protocol, bits and code; duplicate responses still
  indicate duplicate=true and are not counted twice.
- No change to restore timing, commands, file format, fast OTA or IR protocols.

The timestamp on the server is when it received the report, not the exact
hardware transmission instant. It is not feedback from the garland.
Host RestoreService tests and C3 compile-time isolation checks passed.
Full PlatformIO builds and hardware OTA validation are still required.

Test by first installing server stage 23.11. Enable a known saved ON restore
plan on the chosen controller and reboot it with the lights safely powered.
After MQTT reconnect, the history should show the new boot and Automatic ON
sent. Confirm the expected light behavior manually.
