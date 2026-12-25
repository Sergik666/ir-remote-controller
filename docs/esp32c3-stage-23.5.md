# Stage 23.5: ESP32-C3 MQTT TLS

Use esp32c3_stable (Arduino ESP32 2.0.17 / Espressif32 6.12.0), COM8.
Firmware base 1.8.2 is unchanged; device info additionally identifies
ESP32-C3 SuperMini, platform ESP32-C3, and stage 23.5. The shared MqttService
uses the existing 256dpi MQTT library, command FIFO, response format,
request ID deduplication, and last will. The ESP8266 preprocessed
MqttService implementation and header are unchanged.

C3 uses WiFiClientSecure with the existing ISRG Root X1 trust anchor,
waits for NTP, and does not call setInsecure. The secure client timeouts
are configured in seconds, whereas the MQTT library timeout is in ms.
MQTT connection attempts are synchronous and can delay local HTTP during
a failed handshake; check on real hardware. The MQTT packet buffer is
1024 bytes. No OTA staging, flash updates, boot restore or IR RX.
These capabilities are expressly false in device info.

## First boot and provisioning

1. In VS Code use Build, Upload, Monitor on esp32c3_stable only. Do not
   upload a filesystem image or change partitions. If build size exceeds
   the existing app slot, stop and send the build result.
2. Confirm stage 23.5, Wi-Fi connection, LittleFS ready and MQTT disabled.
   C3 settings are stored in /config-c3.json, not /config.json. A copied
   ESP8266 config is not automatically used.
3. Open http://192.168.50.157/ (or current IP), click the gear, then
   MQTT settings. The direct route is /settings/mqtt.
   Login is admin and the existing local SETTINGS_PASSWORD in the ignored
   include/settings_auth.h. If missing or default, the page returns 503
   and requires a locally chosen password at least 16 characters long;
   copy settings_auth.example.h locally and change the placeholder.
   Never commit the local password or configuration. HTTP is not encrypted.
4. On IR Remote Server, add a **new device** for ESP32-C3 and provision its
   own MQTT credentials. Do not reprovision or copy the existing D1 device
   or its credentials. Its broker client ID, username and topic prefix
   must be distinct. Keep the old controller online.
5. Paste only the newly generated device JSON into the C3 import box,
   press Import JSON, review fields, and Save settings with MQTT enabled.
   The password is never returned by GET /api/settings/mqtt or logged.
6. Wait for Wi-Fi, NTP, MQTT connection and info/availability publication.
   Verify the server displays two independent online controllers.
7. Run a ping test against the C3, then an IR command on the C3. Verify
   physical transmission and response; use a second request with the same
   request ID to test duplicate suppression if needed. Disable MQTT via
   local settings if a problem arises. Do not test OTA or restore yet.

The existing server's device provisioning returns distinct client_id,
username, password and ir/devices/<device_id>/ topic prefix. The custom
header protects state-changing settings from ordinary cross-site form posts;
credentials and local IR control remain intended for a trusted LAN only.

## Host checks

`python tools/c3_mqtt_test/check_port.py` checks compile-time isolation
and required TLS/capability markers using cpp. With --baseline pointing
to the original 1.8.2 source ZIP it also compares the preprocessed
ESP8266 MQTT source and header. This is not a real compile or TLS test.

`python tools/c3_web_test/run.py` tests the prior C3 local remote module
using a mock WebServer (MQTT-disabled variant). The existing host
MQTT OTA, restore and OTA regression tests can also be run. Actual
PlatformIO compilation, on-board TLS and server interoperability
must be verified before this stage is committed as tested.
