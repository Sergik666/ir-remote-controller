# ESP32-C3 stage 23.2
Base: firmware 1.8.2, commit 483105f. The primary PlatformIO configuration
includes d1, d1_ota, esp32c3_bringup, and esp32c3. The d1 and d1_ota
options are unchanged. Both C3 environments use the platform version (9.0.0)
that passed stage 23.1 and local COM8; change both ports if Windows assigns a
different one. Do not use automatic port selection with both boards connected.

Stage 23.2 is a temporary firmware for testing shared WiFiService and
ConfigService (LittleFS). It uses the existing ignored wifi_config.h.
No MQTT connection, IR commands, restore, or OTA activation are performed.
The local read-only HTTP API is at / or /api/status. It is not the full IR UI.
The old firmware_version.h stays at 1.8.2; this is not a release.

In VS Code select esp32c3, Build > Upload > Monitor. Do not connect IR modules.
If LittleFS mount fails on the new board, the firmware continues without
storage. No auto-format or uploadfs is performed; initialize the C3 filesystem
explicitly only after confirming it has no data to preserve. Do not upload
a filesystem image to the ESP8266. Share the log and /api/status response.

The previous platformio.esp32c3-bringup.ini is no longer imported.
The diagnostic environment is now defined in platformio.ini directly.

## Stage 23.2.1: Wi-Fi diagnostics
When the C3 repeatedly reports status 6 or 0, install this patch. The serial
monitor reports C3 WIFI DIAG every 10 seconds: scan count, matching SSID count,
best matching RSSI/channel/auth and last disconnect reason. The original 23.2.1 logs only the configured SSID. In 23.2.2 all discovered
network names, RSSI, channel and authentication type are printed per scan;
passwords are never logged. Automatic reconnect is disabled on C3;
each 60 s attempt is followed by disconnect, a 1.5 s settle interval, and a new
scan/attempt. No changes to the ESP8266 reconnect code or to LittleFS.

Host test (mock Wi-Fi API, not a hardware build):
```sh
g++ -std=c++11 -Wall -Wextra -Werror -DARDUINO_ARCH_ESP32 -DCONFIG_IDF_TARGET_ESP32C3=1 -Itools/c3_wifi_test/stubs -Iinclude src/services/wifi_service.cpp tools/c3_wifi_test/test.cpp -o /tmp/c3-wifi-test
/tmp/c3-wifi-test
```


## Stage 23.2.5: SuperMini Wi-Fi TX power workaround

The actual board repeatedly reported AUTH_EXPIRE in both Arduino Core
4.0.0 and 2.0.17; scanning worked but its SoftAP was not visible. A limit
of 8.5 dBm immediately after WiFi.softAP allowed a phone to connect and
send an HTTP request. The same limit immediately after WiFi.begin allowed
the board to join the home WPA2 network and obtain an IPv4 address.

All C3 Wi-Fi tests and WiFiService now use a shared C3-only radio helper.
The ESP8266 code does not include it. A new connection attempt reapplies
the limit and logs success/failure. First test esp32c3_stable (Arduino
2.0.17); do not change the SDK simultaneously with the radio test.
