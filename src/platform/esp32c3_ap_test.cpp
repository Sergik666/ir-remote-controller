// Independent SoftAP test. No station connection, credentials from the
// controller, filesystem, IR, MQTT, routing or firmware updates.
#if defined(IR_REMOTE_C3_AP_TEST)
#include <Arduino.h>
#include <WiFi.h>
#include "platform/esp32c3_wifi_radio.h"
#include <WebServer.h>
#include <esp_system.h>

#if !defined(CONFIG_IDF_TARGET_ESP32C3)
#error This test is for ESP32-C3 only
#endif

namespace {
constexpr char AP_SSID[] = "IR-C3-test";
char testPassword[17] = {};
WebServer server(80);
bool apReady = false;
unsigned long lastReport = 0;

void report() {
    Serial.printf("C3 AP uptime=%lu ready=%s clients=%u heap=%lu\n",
        millis()/1000UL, apReady ? "yes" : "no",
        apReady ? (unsigned)WiFi.softAPgetStationNum() : 0U,
        (unsigned long)ESP.getFreeHeap());
    if (apReady) {
        Serial.printf("C3 AP SSID=%s temporary_password=%s IP=%s\n",
            AP_SSID, testPassword, WiFi.softAPIP().toString().c_str());
    }
}
}  // namespace

void setup() {
    Serial.begin(115200);
    delay(3000);
    Serial.printf("\nESP32-C3 AP ONLY; SDK=%s\n", ESP.getSdkVersion());
    WiFi.mode(WIFI_AP);
    // Temporary per-boot password; no stored home-network credentials used.
    snprintf(testPassword, sizeof(testPassword), "c3%08lx%04lx",
        (unsigned long)esp_random(), (unsigned long)(esp_random() & 0xffffU));
    apReady = WiFi.softAP(AP_SSID, testPassword, 6, 0, 1);
    if (apReady) {
        applyEsp32C3WifiTxPower();
        server.on("/", HTTP_GET, []() {
            Serial.println("C3 AP HTTP request received");
            server.send(200, "text/plain", "ESP32-C3 AP OK");
        });
        server.onNotFound([]() { server.send(404, "text/plain", "AP test"); });
        server.begin();
    } else {
        Serial.println("C3 AP start failed");
    }
    report();
}

void loop() {
    if (apReady) server.handleClient();
    const unsigned long now = millis();
    if (now - lastReport >= 5000UL) {
        lastReport = now;
        report();
    }
    delay(10);
}
#endif
