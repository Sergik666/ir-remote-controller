# ESP32-C3 Wi-Fi-only test
Select esp32c3_wifi_test in PlatformIO (Espressif32 6.12.0 / Arduino 2.0.17).
This environment compiles only the standalone test file, not the application
services. Ports are COM8 as previously confirmed. The existing wifi_config.h
provides the target SSID/password; the password is not logged.

Test A directly calls WiFi.begin, without an explicit scan or radio tuning.
If connected, it logs the IP, then scans nearby networks once. If no
connection after 30s, disconnect without erasing credentials, wait 2s,
list scanned networks, and try test B. Periodic status continues after the
two test phases. Read the log for WIFI TEST A/B, WIFI SCAN and disconnect
reason. No manual retry loop, LittleFS, IR, HTTP, MQTT or OTA in this test.
No password output. Stop the monitor before uploading and verify the COM port.
