// Temporary entry point for stages 23.2 through 23.9. Normal d1 builds do not compile
// any ESP32-specific code from this file.
#if defined(IR_REMOTE_C3_STAGE)
#include <Arduino.h>
#include <ArduinoJson.h>
#include <LittleFS.h>
#include <WebServer.h>
#include <esp_ota_ops.h>
#include "firmware_version.h"
#include "platform/reset_reason.h"
#include "services/config_service.h"
#include "services/wifi_service.h"
#if defined(IR_REMOTE_C3_IR_ENABLED)
#include "services/ir_service.h"
#include "platform/esp32c3_local_web.h"
#endif

#if defined(IR_REMOTE_C3_MQTT_ENABLED)
#include "services/mqtt_service.h"
#include "platform/esp32c3_mqtt_web.h"
#if defined(IR_REMOTE_C3_LOCAL_OTA)
#include "platform/esp32c3_ota_web.h"
#if defined(IR_REMOTE_C3_RESTORE_ENABLED)
#include "platform/esp32c3_restore_web.h"
#endif
#endif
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
IRService ir(IR_SEND_PIN);
#if defined(IR_REMOTE_C3_MQTT_ENABLED)
#if defined(IR_REMOTE_C3_RESTORE_ENABLED)
RestoreService restore(ir);
MqttService mqtt(config, ir, restore);
#else
MqttService mqtt(config, ir);
#endif
#if defined(IR_REMOTE_C3_LOCAL_OTA)
#if defined(IR_REMOTE_C3_RESTORE_ENABLED)
constexpr const char* STAGE = "23.12.1";
#elif defined(IR_REMOTE_C3_REMOTE_OTA)
constexpr const char* STAGE = "23.8";
#else
constexpr const char* STAGE = "23.6";
#endif
OtaService ota(mqtt);
#else
constexpr const char* STAGE = "23.5";
#endif
#else
constexpr const char* STAGE = "23.4";
#endif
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
    doc["reset_reason"] = controllerResetReason();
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
#if defined(IR_REMOTE_C3_RESTORE_ENABLED)
    doc["restore_supported"] = true;
    doc["restore_enabled"] = restore.plan().enabled;
    doc["restore_boot_status"] = restore.bootStatus();
    doc["restore_steps_sent"] = restore.sent();
#else
    doc["restore_supported"] = false;
#endif
#if defined(IR_REMOTE_C3_IR_ENABLED)
    doc["local_web_enabled"] = true;
#else
    doc["local_web_enabled"] = false;
#endif
#if defined(IR_REMOTE_C3_MQTT_ENABLED)
    doc["mqtt_supported"] = true;
    doc["mqtt_enabled"] = config.mqtt().enabled;
    doc["mqtt_status"] = mqtt.status();
#else
    doc["mqtt_supported"] = false;
    doc["mqtt_enabled"] = false;
    doc["mqtt_status"] = "disabled";
#endif
#if defined(IR_REMOTE_C3_LOCAL_OTA)
    doc["ota_enabled"] = true;
    doc["ota_state"] = ota.state();
#if defined(IR_REMOTE_C3_REMOTE_OTA)
    doc["remote_ota_enabled"] = true;
    doc["remote_ota_busy"] = mqtt.remoteOtaBusy();
#endif
    const auto* running = esp_ota_get_running_partition();
    doc["running_partition"] = running ? running->label : "none";
    doc["next_ota_partition"] = next ? next->label : "none";
#else
    doc["ota_enabled"] = false;
#endif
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
    Serial.printf("C3 BOOT reset_reason=%s\n", controllerResetReason());
#if defined(IR_REMOTE_C3_IR_ENABLED)
    ir.begin();
#if defined(IR_REMOTE_C3_RESTORE_ENABLED)
    Serial.printf("C3 IR TX ready: GPIO%u, NEC\n", (unsigned)IR_SEND_PIN);
#else
    Serial.printf("C3 IR TX ready: GPIO%u, NEC; no automatic transmission\n", (unsigned)IR_SEND_PIN);
#endif
#if defined(IR_REMOTE_C3_MQTT_ENABLED)
#if defined(IR_REMOTE_C3_LOCAL_OTA)
#if defined(IR_REMOTE_C3_RESTORE_ENABLED)
    Serial.println("WiFi + LittleFS + local web + MQTT TLS + browser/MQTT OTA + boot restore; IR RX disabled");
#elif defined(IR_REMOTE_C3_REMOTE_OTA)
    Serial.println("WiFi + LittleFS + local web + MQTT TLS + browser/MQTT OTA; restore, IR RX disabled");
#else
    Serial.println("WiFi + LittleFS + local web + MQTT TLS + browser OTA; remote OTA, restore, IR RX disabled");
#endif
#else
    Serial.println("WiFi + LittleFS + local web + MQTT TLS; OTA, restore, IR RX disabled");
#endif
#else
    Serial.println("WiFi + LittleFS + local web remote; MQTT, OTA, IR RX disabled");
#endif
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
#if defined(IR_REMOTE_C3_RESTORE_ENABLED)
    // Same bounded, yielding offline replay as D1: no network startup
    // until saved IR steps finish. Missing/invalid/disabled plans skip it.
    restore.begin(fsReady);
    if (restore.busy()) {
        Serial.println("RESTORE network startup deferred");
        while (restore.busy()) {
            restore.loop();
            delay(1);
        }
    }
#endif
    wifi.begin();
    server.on("/api/status", HTTP_GET, status);
#if defined(IR_REMOTE_C3_IR_ENABLED)
#if defined(IR_REMOTE_C3_LOCAL_OTA)
    registerC3LocalWeb(server, ir, ota);
#else
    registerC3LocalWeb(server, ir);
#endif
#if defined(IR_REMOTE_C3_MQTT_ENABLED)
#if defined(IR_REMOTE_C3_LOCAL_OTA)
    registerC3MqttWeb(server, config, mqtt, ota);
    registerC3OtaWeb(server, ota);
#if defined(IR_REMOTE_C3_RESTORE_ENABLED)
    registerC3RestoreWeb(server, restore, ota);
#endif
    ota.begin();
#else
    registerC3MqttWeb(server, config, mqtt);
#endif
    mqtt.begin();
#endif
#else
    server.on("/", HTTP_GET, status);
    server.onNotFound([]() { server.send(404, "text/plain", "Stage 23.2: diagnostic API only"); });
#endif
}

void loop() {
    wifi.loop();
    if (wifi.isConnected()) {
        if (!httpStarted) {
            server.begin();
            httpStarted = true;
#if defined(IR_REMOTE_C3_IR_ENABLED)
            Serial.println("HTTP local remote started");
#else
            Serial.println("HTTP diagnostics started");
#endif
            Serial.print("Open http://");
            Serial.println(WiFi.localIP());
#if defined(IR_REMOTE_C3_IR_ENABLED)
            Serial.print("Controller diagnostics: http://");
            Serial.print(WiFi.localIP());
            Serial.println("/api/status");
#endif
        }
        server.handleClient();
    }
#if defined(IR_REMOTE_C3_MQTT_ENABLED)
#if defined(IR_REMOTE_C3_LOCAL_OTA)
    ota.loop();
#endif
    mqtt.loop();
#endif
    const unsigned long now = millis();
    if (now - lastReport >= 10000UL) {
        lastReport = now;
        Serial.printf("C3 NET uptime=%lu wifi=%d rssi=%ld heap=%lu min_heap=%lu max_block=%lu fs=%s\n",
                      now / 1000UL, (int)WiFi.status(),
                      wifi.isConnected() ? (long)WiFi.RSSI() : 0L,
                      (unsigned long)ESP.getFreeHeap(), (unsigned long)ESP.getMinFreeHeap(),
                      (unsigned long)ESP.getMaxAllocHeap(), fsReady ? "ready" : "unavailable");
#if defined(IR_REMOTE_C3_MQTT_ENABLED)
        Serial.printf("C3 MQTT status=%s\n", mqtt.status());
#endif
    }
    delay(1);
}
#endif
