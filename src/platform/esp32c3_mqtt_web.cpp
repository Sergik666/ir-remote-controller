#if defined(IR_REMOTE_C3_MQTT_ENABLED)
#include "platform/esp32c3_mqtt_web.h"
#include "platform/esp32c3_mqtt_page.h"
#include <ArduinoJson.h>
#include <cstring>
#if __has_include("settings_auth.h")
#include "settings_auth.h"
#else
#include "settings_auth.example.h"
#endif

namespace {
bool authorize(WebServer& server) {
    server.sendHeader("Cache-Control", "no-store");
    server.sendHeader("X-Content-Type-Options", "nosniff");
    server.sendHeader("X-Frame-Options", "DENY");
    if (strlen(SETTINGS_PASSWORD) < 16 || strcmp(SETTINGS_PASSWORD, "CHANGE_ME_BEFORE_BUILD") == 0) {
        server.send(503, "text/plain", "Settings password not configured");
        return false;
    }
    if (server.authenticate("admin", SETTINGS_PASSWORD)) return true;
    server.requestAuthentication(BASIC_AUTH, "Controller settings");
    return false;
}

void getSettings(WebServer& server, ConfigService& config) {
    if (!authorize(server)) return;
    const auto& c = config.mqtt();
    JsonDocument doc;
    doc["enabled"] = c.enabled;
    doc["host"] = c.host;
    doc["port"] = c.port;
    doc["tls"] = c.tls;
    doc["username"] = c.username;
    doc["client_id"] = c.client_id;
    doc["topic_prefix"] = c.topic_prefix;
    doc["has_password"] = c.password.length() != 0;
    String result;
    if (doc.overflowed() || !serializeJson(doc, result)) {
        server.send(503, "text/plain", "Insufficient memory");
        return;
    }
    server.send(200, "application/json", result);
}

void saveSettings(WebServer& server, ConfigService& config) {
    if (!authorize(server)) return;
    if (server.header("X-Settings-Request") != "1" ||
        !server.header("Content-Type").startsWith("application/json")) {
        server.send(403, "text/plain", "Invalid request headers"); return;
    }
    if (!server.hasArg("plain") || server.arg("plain").length() > 4096) {
        server.send(400, "text/plain", "Invalid request size"); return;
    }
    JsonDocument doc;
    auto error = deserializeJson(doc, server.arg("plain"), DeserializationOption::NestingLimit(3));
    if (error || !doc["enabled"].is<bool>() || !doc["tls"].is<bool>() ||
        !doc["port"].is<uint16_t>() || !doc["host"].is<const char*>() ||
        !doc["username"].is<const char*>() || !doc["client_id"].is<const char*>() ||
        !doc["topic_prefix"].is<const char*>() || !doc["password"].is<const char*>()) {
        server.send(400, "text/plain", "Invalid configuration"); return;
    }
    MqttConfig c;
    c.enabled = doc["enabled"].as<bool>();
    c.tls = doc["tls"].as<bool>();
    c.port = doc["port"].as<uint16_t>();
    c.host = doc["host"].as<String>();
    c.username = doc["username"].as<String>();
    c.client_id = doc["client_id"].as<String>();
    c.topic_prefix = doc["topic_prefix"].as<String>();
    c.password = doc["password"].as<String>();
    const auto& old = config.mqtt();
    if (!c.password.length() && c.username == old.username && c.host == old.host &&
        c.port == old.port && c.client_id == old.client_id && c.topic_prefix == old.topic_prefix)
        c.password = old.password;
    if (!config.save(c)) {
        server.send(400, "text/plain", "Invalid settings or storage error"); return;
    }
    server.send(200, "application/json", "{\"success\":true}");
}
}

void registerC3MqttWeb(WebServer& server, ConfigService& config, MqttService& mqtt
#if defined(IR_REMOTE_C3_LOCAL_OTA)
    , OtaService& ota
#endif
) {
    // Headers are collected by registerC3LocalWeb, including the IR header.
    server.on("/settings/mqtt", HTTP_GET, [&server]() {
        if (!authorize(server)) return;
        server.send_P(200, "text/html; charset=utf-8", C3_MQTT_PAGE);
    });
    server.on("/api/settings/mqtt", HTTP_GET, [&server,&config]() { getSettings(server,config); });
    server.on("/api/settings/mqtt", HTTP_POST, [&server,&config
#if defined(IR_REMOTE_C3_LOCAL_OTA)
        ,&ota
#endif
    ]() {
#if defined(IR_REMOTE_C3_LOCAL_OTA)
        if (ota.blocksControl()) {
            server.send(409, "text/plain", "OTA busy"); return;
        }
#endif
        saveSettings(server,config);
    });
    server.on("/api/mqtt/status", HTTP_GET, [&server,&config,&mqtt]() {
        const auto& c = config.mqtt();
        JsonDocument doc;
        doc["enabled"] = c.enabled;
        doc["status"] = mqtt.status();
        doc["connected"] = mqtt.isConnected();
        doc["tls"] = c.tls;
        doc["wifi_connected"] = WiFi.status() == WL_CONNECTED;
        doc["wifi_rssi"] = WiFi.status() == WL_CONNECTED ? WiFi.RSSI() : 0;
        doc["free_heap"] = ESP.getFreeHeap();
        doc["uptime"] = millis()/1000UL;
        String result;
        server.sendHeader("Cache-Control", "no-store");
        if (doc.overflowed() || !serializeJson(doc, result)) {
            server.send(503, "text/plain", "Insufficient memory"); return;
        }
        server.send(200, "application/json", result);
    });
}
#endif
