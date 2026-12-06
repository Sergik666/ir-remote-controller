#include "services/web_service.h"
#include "web_assets.generated.h"
#include <ArduinoJson.h>
#include "settings_page.h"
#if __has_include("settings_auth.h")
#include "settings_auth.h"
#else
#include "settings_auth.example.h"
#endif

void WebService::begin() {
    server_.on("/", HTTP_GET, [this]() {
        server_.sendHeader("Cache-Control", "no-cache");
        server_.send_P(200, "text/html; charset=utf-8", WEB_INDEX);
    });
    server_.on("/style.css", HTTP_GET, [this]() {
        server_.sendHeader("Cache-Control", "no-cache");
        server_.send_P(200, "text/css; charset=utf-8", WEB_STYLE);
    });
    server_.on("/app.js", HTTP_GET, [this]() {
        server_.sendHeader("Cache-Control", "no-cache");
        server_.send_P(200, "application/javascript; charset=utf-8", WEB_APP);
    });
    server_.on("/favicon.ico", HTTP_GET, [this]() {
        server_.send(204, "text/plain", "");
    });
    server_.collectHeaders("Content-Type", "X-Settings-Request");
    server_.on("/settings", HTTP_GET, [this]() {
        if (!authorizeSettings()) return;
        server_.send_P(200, "text/html", SETTINGS_PAGE);
    });
    server_.on("/api/settings/mqtt", HTTP_GET, [this]() { getSettings(); });
    server_.on("/api/settings/mqtt", HTTP_POST, [this]() { saveSettings(); });
    server_.on("/api/mqtt/status", HTTP_GET, [this]() { getMqttStatus(); });
    server_.on("/api/commands", HTTP_GET, [this]() {
        server_.send(200, "application/json", ir_.commandsJson());
    });
    server_.onNotFound([this]() {
        if (server_.method() == HTTP_POST && server_.uri().startsWith("/api/send/")) {
            handleSendCommand();
        } else {
            server_.send(404, "text/plain", "Not found");
        }
    });
    server_.begin();
    Serial.println("HTTP server started");
}

void WebService::handleSendCommand() {
    if (ir_.sendCommand(server_.uri().substring(10))) {
        server_.send(200, "application/json", "{\"success\":true}");
    } else {
        server_.send(404, "application/json", "{\"error\":\"Unknown command\"}");
    }
}

void WebService::loop() { server_.handleClient(); }


bool WebService::authorizeSettings() {
    server_.sendHeader("Cache-Control", "no-store");
    server_.sendHeader("X-Content-Type-Options", "nosniff");
    server_.sendHeader("X-Frame-Options", "DENY");
    if (strlen(SETTINGS_PASSWORD) < 16 || strcmp(SETTINGS_PASSWORD, "CHANGE_ME_BEFORE_BUILD") == 0) {
        server_.send(503, "text/plain", "Settings password not configured");
        return false;
    }
    if (server_.authenticate("admin", SETTINGS_PASSWORD)) return true;
    server_.requestAuthentication(BASIC_AUTH, "Controller settings");
    return false;
}

void WebService::getSettings() {
    if (!authorizeSettings()) return;
    const auto& c = config_.mqtt();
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
    serializeJson(doc, result);
    server_.send(200, "application/json", result);
}

void WebService::saveSettings() {
    if (!authorizeSettings()) return;
    if (server_.header("X-Settings-Request") != "1" || !server_.header("Content-Type").startsWith("application/json")) {
        server_.send(403, "text/plain", "Invalid request headers"); return;
    }
    if (!server_.hasArg("plain") || server_.arg("plain").length() > 4096) {
        server_.send(400, "text/plain", "Invalid request size"); return;
    }
    JsonDocument doc;
    auto error = deserializeJson(doc, server_.arg("plain"), DeserializationOption::NestingLimit(3));
    if (error || !doc["enabled"].is<bool>() || !doc["tls"].is<bool>() ||
        !doc["port"].is<uint16_t>() || !doc["host"].is<const char*>() ||
        !doc["username"].is<const char*>() || !doc["client_id"].is<const char*>() ||
        !doc["topic_prefix"].is<const char*>() || !doc["password"].is<const char*>()) {
        server_.send(400, "text/plain", "Invalid configuration"); return;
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
    if (!c.password.length() && c.username == config_.mqtt().username && c.host == config_.mqtt().host && c.port == config_.mqtt().port && c.client_id == config_.mqtt().client_id && c.topic_prefix == config_.mqtt().topic_prefix) c.password = config_.mqtt().password;
    if (!config_.save(c)) { server_.send(400, "text/plain", "Invalid settings or storage error"); return; }
    server_.send(200, "application/json", "{\"success\":true}");
}

void WebService::getMqttStatus() {
    const auto& c = config_.mqtt();
    const bool wifi = WiFi.status() == WL_CONNECTED;
    const char* state = mqtt_.status();
    char payload[256];
    const int n = snprintf(payload, sizeof(payload),
        "{\"enabled\":%s,\"status\":\"%s\",\"connected\":%s,\"tls\":%s,"
        "\"wifi_connected\":%s,\"wifi_rssi\":%ld,\"free_heap\":%u,\"uptime\":%lu}",
        c.enabled ? "true" : "false", state,
        strcmp(state, "connected") == 0 ? "true" : "false",
        c.tls ? "true" : "false", wifi ? "true" : "false",
        wifi ? static_cast<long>(WiFi.RSSI()) : 0L,
        static_cast<unsigned>(ESP.getFreeHeap()), millis() / 1000UL);
    server_.sendHeader("Cache-Control", "no-store");
    if (n < 0 || static_cast<size_t>(n) >= sizeof(payload)) {
        server_.send(500, "application/json", "{\"error\":\"status_overflow\"}");
        return;
    }
    server_.send(200, "application/json", payload);
}
