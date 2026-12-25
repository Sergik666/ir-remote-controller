// Temporary entry point for stages 23.2 and 23.3. Normal d1 builds do not compile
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
#if defined(IR_REMOTE_C3_IR_ENABLED)
#include "services/ir_service.h"
#include "platform/esp32c3_ir_test_page.h"
#endif

#if !defined(CONFIG_IDF_TARGET_ESP32C3)
#error This stage is intended for ESP32-C3 only
#endif

namespace {
WiFiService wifi;
ConfigService config;
WebServer server(80);
#if defined(IR_REMOTE_C3_IR_ENABLED)
constexpr uint16_t IR_SEND_PIN = 4;
constexpr const char* STAGE = "23.3";
IRService ir(IR_SEND_PIN);
#else
constexpr const char* STAGE = "23.2";
#endif
bool fsReady = false;
bool httpStarted = false;
unsigned long lastReport = 0;

void status() {
    JsonDocument doc;
    doc["hardware"] = "ESP32-C3 SuperMini";
    doc["stage"] = STAGE;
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
#if defined(IR_REMOTE_C3_IR_ENABLED)
    doc["ir_enabled"] = true;
    doc["ir_send_gpio"] = IR_SEND_PIN;
#else
    doc["ir_enabled"] = false;
#endif
    doc["ir_receive_enabled"] = false;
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
    Serial.printf("\nIR Remote Controller - ESP32-C3 stage %s (base %s)\n", STAGE, FIRMWARE_VERSION);
#if defined(IR_REMOTE_C3_IR_ENABLED)
    ir.begin();
    Serial.printf("C3 IR TX ready: GPIO%u, NEC; no automatic transmission\n", (unsigned)IR_SEND_PIN);
    Serial.println("WiFi + LittleFS + local IR test; MQTT, OTA, IR RX disabled");
#else
    Serial.println("WiFi + LittleFS + read-only diagnostics; IR, MQTT, OTA disabled");
#endif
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
#if defined(IR_REMOTE_C3_IR_ENABLED)
    const char* headerKeys[] = {"X-IR-Test-Request"};
    server.collectHeaders(headerKeys, 1);
    server.on("/ir-test", HTTP_GET, []() {
        server.sendHeader("Cache-Control", "no-store");
        server.sendHeader("X-Frame-Options", "DENY");
        server.send_P(200, "text/html; charset=utf-8", C3_IR_TEST_PAGE);
    });
    server.on("/api/commands", HTTP_GET, []() {
        server.send(200, "application/json", ir.commandsJson());
    });
    server.onNotFound([]() {
        if (server.method() == HTTP_POST && server.uri().startsWith("/api/send/")) {
            // A custom request header prevents ordinary cross-site form posts.
            // This diagnostic interface is intended for the trusted LAN only.
            if (server.header("X-IR-Test-Request") != "1") {
                server.send(403, "application/json", "{\"error\":\"missing_test_header\"}");
            } else if (ir.sendCommand(server.uri().substring(10))) {
                server.send(200, "application/json", "{\"success\":true}");
            } else {
                server.send(404, "application/json", "{\"error\":\"unknown_command\"}");
            }
        } else {
            server.send(404, "text/plain", "Not found");
        }
    });
#else
    server.onNotFound([]() { server.send(404, "text/plain", "Stage 23.2: diagnostic API only"); });
#endif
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
#if defined(IR_REMOTE_C3_IR_ENABLED)
            Serial.print("IR test: http://");
            Serial.print(WiFi.localIP());
            Serial.println("/ir-test");
#endif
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
