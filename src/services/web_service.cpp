#include "services/web_service.h"
#include "web_assets.generated.h"
#include <ArduinoJson.h>
#include <cstring>
#include "settings_page.h"
#include "restore_page.h"
#include "ota_page.h"
#include "firmware_version.h"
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
    server_.collectHeaders("Content-Type", "X-Settings-Request", "X-Firmware-Size", "X-Firmware-CRC32");
    server_.on("/settings", HTTP_GET, [this]() {
        if (!authorizeSettings()) return;
        server_.send_P(200, "text/html", SETTINGS_PAGE);
    });
    server_.on("/settings/restore", HTTP_GET, [this]() {
        if (!authorizeSettings()) return;
        server_.send_P(200, "text/html; charset=utf-8", RESTORE_PAGE);
    });
    server_.on("/settings/ota", HTTP_GET, [this]() {
        if (!authorizeSettings()) return;
        server_.send_P(200, "text/html; charset=utf-8", OTA_PAGE);
    });
    server_.on("/api/settings/ota", HTTP_GET, [this]() { getOtaStatus(); });
    server_.on("/api/settings/ota/arm", HTTP_POST, [this]() { changeOtaWindow(true); });
    server_.on("/api/settings/ota/web/arm", HTTP_POST, [this]() { changeOtaWindow(true, true); });
    server_.on("/api/settings/ota/web/upload", HTTP_POST, [this]() { finishWebUpload(); },
        [this]() { handleWebUpload(); });
    server_.on("/api/settings/ota/cancel", HTTP_POST, [this]() { changeOtaWindow(false); });
    server_.on("/api/settings/restore", HTTP_GET, [this]() { getRestoreSettings(); });
    server_.on("/api/settings/restore", HTTP_POST, [this]() { saveRestoreSettings(); });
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
    if (rejectOtaBusy()) return;
    if (restore_.busy()) {
        server_.send(409, "application/json", "{\"error\":\"boot_restore_busy\"}");
        return;
    }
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
    if (!authorizeSettings() || rejectOtaBusy()) return;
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

namespace {
bool parseRestoreCode(JsonVariantConst value, uint32_t& result) {
    JsonString str = value.as<JsonString>();
    if (str.isNull() || !str.size() || str.size() > 8 ||
        strlen(str.c_str()) != str.size()) return false;
    result = 0;
    for (size_t i = 0; i < str.size(); ++i) {
        const char ch = str.c_str()[i];
        uint8_t digit;
        if (ch >= '0' && ch <= '9') digit = ch - '0';
        else if (ch >= 'a' && ch <= 'f') digit = ch - 'a' + 10;
        else if (ch >= 'A' && ch <= 'F') digit = ch - 'A' + 10;
        else return false;
        result = (result << 4) | digit;
    }
    return true;
}
}

void WebService::getRestoreSettings() {
    if (!authorizeSettings()) return;
    const auto& plan = restore_.plan();
    JsonDocument doc;
    doc["enabled"] = plan.enabled;
    doc["boot_delay_ms"] = plan.boot_delay_ms;
    doc["storage_ready"] = restore_.storageReady();
    doc["file_status"] = restore_.fileStatus();
    doc["boot_status"] = restore_.bootStatus();
    doc["busy"] = restore_.busy();
    doc["steps_sent"] = restore_.sent();
    doc["boot_steps"] = restore_.bootCount();
    JsonArray steps = doc["steps"].to<JsonArray>();
    for (uint8_t i = 0; i < plan.count; ++i) {
        JsonObject step = steps.add<JsonObject>();
        char code[9];
        snprintf(code, sizeof(code), "%08lX", static_cast<unsigned long>(plan.steps[i].code));
        step["code"] = String(code);
        step["delay_ms"] = plan.steps[i].delay_ms;
    }
    String result;
    if (doc.overflowed() || !serializeJson(doc, result)) {
        server_.send(503, "text/plain", "Insufficient memory"); return;
    }
    server_.send(200, "application/json", result);
}

void WebService::saveRestoreSettings() {
    if (!authorizeSettings() || rejectOtaBusy()) return;
    if (server_.header("X-Settings-Request") != "1" ||
        !server_.header("Content-Type").startsWith("application/json")) {
        server_.send(403, "text/plain", "Invalid request headers"); return;
    }
    if (restore_.busy()) {
        server_.send(409, "text/plain", "Boot restore busy"); return;
    }
    if (!restore_.storageReady()) {
        server_.send(503, "text/plain", "Storage unavailable"); return;
    }
    if (!server_.hasArg("plain") || server_.arg("plain").length() > 1024) {
        server_.send(400, "text/plain", "Invalid request size"); return;
    }
    JsonDocument doc;
    auto error = deserializeJson(doc, server_.arg("plain"), DeserializationOption::NestingLimit(4));
    JsonObjectConst root = doc.as<JsonObjectConst>();
    JsonArrayConst steps = root["steps"].as<JsonArrayConst>();
    if (error || root.isNull() || root.size() != 3 || !root["enabled"].is<bool>() ||
        !root["boot_delay_ms"].is<uint16_t>() || steps.isNull() || steps.size() > RESTORE_MAX_STEPS) {
        server_.send(400, "text/plain", "Invalid boot plan"); return;
    }
    RestorePlan plan;
    plan.enabled = root["enabled"].as<bool>();
    plan.boot_delay_ms = root["boot_delay_ms"].as<uint16_t>();
    for (JsonVariantConst entry : steps) {
        JsonObjectConst step = entry.as<JsonObjectConst>();
        RestoreStep& dst = plan.steps[plan.count];
        if (step.isNull() || step.size() != 2 || !parseRestoreCode(step["code"], dst.code) ||
            !step["delay_ms"].is<uint16_t>()) {
            server_.send(400, "text/plain", "Invalid boot step"); return;
        }
        dst.delay_ms = step["delay_ms"].as<uint16_t>();
        ++plan.count;
    }
    if (!RestoreService::valid(plan)) {
        server_.send(400, "text/plain", "Invalid delay or step count"); return;
    }
    if (!restore_.save(plan)) {
        server_.send(503, "text/plain", "Boot plan storage error"); return;
    }
    server_.send(200, "application/json", "{\"success\":true}");
}

bool WebService::rejectOtaBusy() {
    if (!ota_.active()) return false;
    server_.send(409, "application/json", "{\"error\":\"ota_busy\"}");
    return true;
}
void WebService::getOtaStatus() {
    if (!authorizeSettings()) return;
    char payload[512];
    const int n = snprintf(payload, sizeof(payload),
        "{\"firmware\":\"%s\",\"flash_real\":%u,\"flash_configured\":%u,"
        "\"sketch_size\":%u,\"ota_free\":%u,\"free_heap\":%u,\"max_block\":%u,"
        "\"configured\":%s,\"flash_ready\":%s,\"active\":%s,\"state\":\"%s\",\"remaining_s\":%u}",
        FIRMWARE_VERSION, ESP.getFlashChipRealSize(), ESP.getFlashChipSize(), ESP.getSketchSize(),
        ESP.getFreeSketchSpace(), ESP.getFreeHeap(), ESP.getMaxFreeBlockSize(),
        ota_.configured() ? "true" : "false", ota_.flashReady() ? "true" : "false",
        ota_.active() ? "true" : "false", ota_.state(), ota_.remainingSeconds());
    if (n < 0 || static_cast<size_t>(n) >= sizeof(payload)) {
        server_.send(500, "text/plain", "Status overflow"); return;
    }
    server_.send(200, "application/json", payload);
}
void WebService::changeOtaWindow(bool arm, bool web) {
    if (!authorizeSettings()) return;
    if (server_.header("X-Settings-Request") != "1" ||
        !server_.header("Content-Type").startsWith("application/json")) {
        server_.send(403, "text/plain", "Invalid request headers"); return;
    }
    if (arm) {
        if (restore_.busy() || !ota_.requestArm(web)) {
            server_.send(409, "text/plain", "Cannot open OTA: check password, flash, Wi-Fi and pending commands"); return;
        }
    } else ota_.requestCancel();
    server_.send(202, "application/json", "{\"success\":true}");
}

bool WebService::webUploadAllowed() {
    return strlen(SETTINGS_PASSWORD) >= 16 &&
        strcmp(SETTINGS_PASSWORD, "CHANGE_ME_BEFORE_BUILD") != 0 &&
        server_.authenticate("admin", SETTINGS_PASSWORD) &&
        server_.header("X-Settings-Request") == "1" &&
        server_.header("Content-Type").startsWith("multipart/form-data");
}

static bool parseUploadNumber(const String& value, unsigned base, uint32_t& out) {
    if (!value.length() || (base == 16 && value.length() != 8) ||
        (base == 10 && value.length() > 10)) return false;
    out = 0;
    for (unsigned i = 0; i < value.length(); ++i) {
        const char c = value[i];
        unsigned d;
        if (c >= '0' && c <= '9') d = c - '0';
        else if (c >= 'a' && c <= 'f') d = c - 'a' + 10;
        else if (c >= 'A' && c <= 'F') d = c - 'A' + 10;
        else return false;
        if (d >= base || out > (0xffffffffUL - d) / base) return false;
        out = out * base + d;
    }
    return true;
}

void WebService::handleWebUpload() {
    // Upload callbacks run before the POST completion handler: authenticate here too.
    if (!webUploadAllowed() || !ota_.webMode()) return;
    HTTPUpload& upload = server_.upload();
    switch (upload.status) {
    case UPLOAD_FILE_START: {
        uint32_t size, crc;
        if (upload.name != "firmware" || !upload.filename.endsWith(".bin") ||
            !parseUploadNumber(server_.header("X-Firmware-Size"), 10, size) ||
            !parseUploadNumber(server_.header("X-Firmware-CRC32"), 16, crc)) {
            ota_.webAbort("invalid_image"); return;
        }
        if (!ota_.webStart(size, crc)) ota_.webAbort("invalid_image");
        break;
    }
    case UPLOAD_FILE_WRITE:
        ota_.webWrite(upload.buf, upload.currentSize); break;
    case UPLOAD_FILE_END:
        ota_.webEnd(); break;
    case UPLOAD_FILE_ABORTED:
        ota_.webAbort("upload_interrupted"); break;
    }
}

void WebService::finishWebUpload() {
    if (!authorizeSettings()) return;
    if (!webUploadAllowed()) {
        server_.send(403, "text/plain", "Invalid upload headers"); return;
    }
    if (!ota_.webCommit()) {
        ota_.webAbort("invalid_image");
        server_.send(400, "text/plain", "Firmware rejected; refresh status before retrying"); return;
    }
    server_.send(200, "application/json", "{\"success\":true}");
}
