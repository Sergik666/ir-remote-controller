# Stage 23.12 — Reset diagnostics (firmware 1.9.1)

Apply over controller 23.11.1 / 1.9.0. Keep the existing filesystem and config.
Build the correct PlatformIO environment: esp32c3_stable or d1. Prefer testing
C3 first; the old D1 version remains compatible with the new server. No
change to Wi-Fi, IR sending, restore, queue, flash layout or OTA protocol.

On C3, `esp_reset_reason()` is mapped to stable short reason values.
On D1, the ESP8266 SDK reset reason is mapped to the same values
(ESP8266 does not separately report brownout here).
Normal boot info includes reset_reason (C3) or rr (D1, to minimize the
512-byte MQTT packet). C3 /api/status and the serial startup line show the
same reason. The server associates the reset cause with the existing boot_id;
MQTT reconnects do not create a new reset. This is a reported category,
not proof of the exact electrical cause. A software reset can be OTA.
The server records observation time, not exact reset time.

Supported labels: power_on, software, brownout, panic, watchdog, external,
deep_sleep, unknown. Do not deliberately create brownout or watchdog
failures to test this feature. Check a normal OTA restart, then a normal
power cycle, and confirm the boot and reason on History.

Host mapping tests (mock platform headers), TLS/capability compile-isolation
checks passed. Actual PlatformIO builds and hardware tests remain required.
