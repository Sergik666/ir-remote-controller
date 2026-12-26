# Stage 23.6: ESP32-C3 local browser firmware OTA

The stable C3 environment gains browser OTA on the trusted LAN. It does not
enable ArduinoOTA, MQTT OTA, automatic rollback, or boot restore. The D1
firmware stays at 1.8.2; the C3 starts at 1.8.3. No partition layout or filesystem
changes are needed. The browser uses the existing controller settings password.
Do not forward the HTTP port; use only trusted firmware and a trusted LAN.
CRC32 and ESP image validation are integrity checks, not signatures.

## Hardware verification in VS Code / PlatformIO

1. Stop the COM8 monitor; select `esp32c3_stable`, Build and Upload over USB.
   Do not Upload Filesystem Image. Open Monitor and check C3 firmware 1.8.3,
   running and next OTA partition messages, Wi-Fi/MQTT online.
2. Open `http://<C3-IP>/settings/ota` and authenticate as admin using the
   existing settings password. Check the two distinct OTA partitions and
   the available bytes. Verify ordinary remote control before upgrading.
3. Open `include/firmware_version.h` and change only the C3 branch 1.8.3
   to 1.8.4. Select **Build**, not Upload. The output application is
   `.pio/build/esp32c3_stable/firmware.bin`.
4. Select this BIN on the C3 browser OTA page and click Upload firmware.
   Leave USB connected for power/monitoring, but do not use USB Upload.
   The device waits for an idle command queue, pauses MQTT and blocks local
   IR commands/settings writes. The upload is CRC32 checked and must have a
   C3 application header. The Arduino ESP32 updater checks the staged image
   and sets the next boot partition only after the full HTTP upload is accepted.
5. Look for `WEB OTA verified; rebooting`. Reopen the OTA/status page after
   reboot. Check C3 version 1.8.4, the formerly inactive partition now running,
   unchanged LittleFS and MQTT reconnect. Check a server ping and a real IR
   command. A successful transfer is not by itself proof of a successful boot.
6. The local OTA window expires after 180 s without upload; failed/incomplete
   transfers abort and MQTT resumes. Keep USB recovery available and do not
   retry blindly if the outcome is unclear.

Never use an ESP8266 BIN, bootloader.bin, partitions.bin, littlefs.bin or a
merged flash image for browser OTA. The project still uses Arduino ESP32
2.0.17 / platform espressif32 6.12.0.

## Host tests

```sh
g++ -std=c++17 -Wall -Wextra -Werror -DIR_REMOTE_C3_LOCAL_OTA=1 -Itools/c3_ota_test/stubs -Itools/ota_test/stubs -Iinclude src/services/ota_service.cpp tools/c3_ota_test/test.cpp -o /tmp/c3-ota-local-test
/tmp/c3-ota-local-test
python tools/c3_web_test/run.py
python tools/c3_mqtt_test/check_port.py
```

Host stubs validate the transfer lifecycle, not real flash, WebServer upload
parsing, or ESP-IDF image verification. Actual PlatformIO compilation and
hardware installation are required before committing the stage.
