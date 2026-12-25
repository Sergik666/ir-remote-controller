// Temporary entry point for stage 23.2. Normal d1 builds do not compile
// any ESP32-specific code from this file.
#if defined(IR_REMOTE_C3_STAGE)
#include <Arduino.h>
#include <ArduinoJson.h>
#include <LittleFS.h>
#include <WebServer.h>
#include <esp_ota_ops.h>
#include "firmware_version.h"
#include "services/config_service.h"
#include "services/wifi_service.h"

#if !defined(CONFIG_IDF_TARGET_ESP32C3)
#error Stage 23.2 is intended for ESP32-C3 only
#endif

namespace {
WiFiService wifi;
ConfigService config;
WebServer server(80);
bool fsReady = false;
bool httpStarted = false;
unsigned long lastReport = 0;

void status() {
    JsonDocument doc;
    doc["hardware"] = "ESP32-C3 SuperMini";
    doc["stage"] = "23.2";
    doc["base_firmware"] = FIRMWARE_VERSION;
    doc["wifi_connected"] = wifi.isConnected();
    doc["ip_address"] = WiFi.localIP().toString();
    doc["wifi_rssi"] = wifi.isConnected() ? WiFi.RSSI() : 0;
    doc["uptime"] = millis() / 1000UL;
    doc["free_heap"] = ESP.getFreeHeap();
    doc["min_heap"] = ESP.getMinFreeHeap();
    doc["max_block"] = ESP.getMaxAllocHeap();
    doc["flash_bytes"] = ESP.getFlashChipSize();
    doc["littlefs_ready"] = fsReady;
    if (fsReady) {
        doc["littlefs_total"] = LittleFS.totalBytes();
        doc["littlefs_used"] = LittleFS.usedBytes();
    }
    const esp_partition_t* next = esp_ota_get_next_update_partition(nullptr);
    doc["ota_partition_bytes"] = next ? next->size : 0U;
    doc["ir_enabled"] = false;
    doc["mqtt_enabled"] = false;
    doc["ota_enabled"] = false;
    String result;
    if (doc.overflowed() || !serializeJson(doc, result)) {
        server.send(503, "text/plain", "Insufficient memory");
        return;
    }
    server.sendHeader("Cache-Control", "no-store");
    server.send(200, "application/json", result);
}
} // namespace

void setup() {
    Serial.begin(115200);
    delay(1500);
    Serial.printf("\nIR Remote Controller - ESP32-C3 stage 23.2 (base %s)\n", FIRMWARE_VERSION);
    Serial.println("WiFi + LittleFS + read-only diagnostics; IR, MQTT, OTA disabled");
    fsReady = config.begin();
    if (fsReady) {
        Serial.printf("LittleFS total=%lu used=%lu\n",
                      (unsigned long)LittleFS.totalBytes(), (unsigned long)LittleFS.usedBytes());
    } else {
        Serial.println("LittleFS unavailable; no automatic format; continuing");
    }
    // Do not act on persisted MQTT or restore settings at this stage.
    wifi.begin();
    server.on("/", HTTP_GET, status);
    server.on("/api/status", HTTP_GET, status);
    server.onNotFound([]() { server.send(404, "text/plain", "Stage 23.2: diagnostic API only"); });
}

void loop() {
    wifi.loop();
    if (wifi.isConnected()) {
        if (!httpStarted) {
            server.begin();
            httpStarted = true;
            Serial.println("HTTP diagnostics started");
            Serial.print("Open http://");
            Serial.println(WiFi.localIP());
        }
        server.handleClient();
    }
    const unsigned long now = millis();
    if (now - lastReport >= 10000UL) {
        lastReport = now;
        Serial.printf("C3 NET uptime=%lu wifi=%d rssi=%ld heap=%lu min_heap=%lu max_block=%lu fs=%s\n",
                      now / 1000UL, (int)WiFi.status(),
                      wifi.isConnected() ? (long)WiFi.RSSI() : 0L,
                      (unsigned long)ESP.getFreeHeap(), (unsigned long)ESP.getMinFreeHeap(),
                      (unsigned long)ESP.getMaxAllocHeap(), fsReady ? "ready" : "unavailable");
    }
    delay(1);
}
#endif
