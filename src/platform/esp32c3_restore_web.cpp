#if defined(IR_REMOTE_C3_RESTORE_ENABLED)
#include "platform/esp32c3_restore_web.h"
#include "restore_page.h"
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

void getRestoreSettings(WebServer& server, RestoreService& restore) {
    if (!authorize(server)) return;
    const auto& plan = restore.plan();
    JsonDocument doc;
    doc["enabled"] = plan.enabled;
    doc["boot_delay_ms"] = plan.boot_delay_ms;
    doc["storage_ready"] = restore.storageReady();
    doc["file_status"] = restore.fileStatus();
    doc["boot_status"] = restore.bootStatus();
    doc["busy"] = restore.busy();
    doc["steps_sent"] = restore.sent();
    doc["boot_steps"] = restore.bootCount();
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
        server.send(503, "text/plain", "Insufficient memory"); return;
    }
    server.send(200, "application/json", result);
}

void saveRestoreSettings(WebServer& server, RestoreService& restore, OtaService& ota) {
    if (!authorize(server)) return;
    if (ota.blocksControl()) { server.send(409, "text/plain", "OTA busy"); return; }
    if (server.header("X-Settings-Request") != "1" ||
        !server.header("Content-Type").startsWith("application/json")) {
        server.send(403, "text/plain", "Invalid request headers"); return;
    }
    if (restore.busy()) {
        server.send(409, "text/plain", "Boot restore busy"); return;
    }
    if (!restore.storageReady()) {
        server.send(503, "text/plain", "Storage unavailable"); return;
    }
    if (!server.hasArg("plain") || server.arg("plain").length() > 1024) {
        server.send(400, "text/plain", "Invalid request size"); return;
    }
    JsonDocument doc;
    auto error = deserializeJson(doc, server.arg("plain"), DeserializationOption::NestingLimit(4));
    JsonObjectConst root = doc.as<JsonObjectConst>();
    JsonArrayConst steps = root["steps"].as<JsonArrayConst>();
    if (error || root.isNull() || root.size() != 3 || !root["enabled"].is<bool>() ||
        !root["boot_delay_ms"].is<uint16_t>() || steps.isNull() || steps.size() > RESTORE_MAX_STEPS) {
        server.send(400, "text/plain", "Invalid boot plan"); return;
    }
    RestorePlan plan;
    plan.enabled = root["enabled"].as<bool>();
    plan.boot_delay_ms = root["boot_delay_ms"].as<uint16_t>();
    for (JsonVariantConst entry : steps) {
        JsonObjectConst step = entry.as<JsonObjectConst>();
        RestoreStep& dst = plan.steps[plan.count];
        if (step.isNull() || step.size() != 2 || !parseRestoreCode(step["code"], dst.code) ||
            !step["delay_ms"].is<uint16_t>()) {
            server.send(400, "text/plain", "Invalid boot step"); return;
        }
        dst.delay_ms = step["delay_ms"].as<uint16_t>();
        ++plan.count;
    }
    if (!RestoreService::valid(plan)) {
        server.send(400, "text/plain", "Invalid delay or step count"); return;
    }
    if (!restore.save(plan)) {
        server.send(503, "text/plain", "Boot plan storage error"); return;
    }
    server.send(200, "application/json", "{\"success\":true}");
}

} // namespace
void registerC3RestoreWeb(WebServer& server, RestoreService& restore, OtaService& ota) {
    server.on("/settings/restore", HTTP_GET, [&server]() {
        if (!authorize(server)) return;
        server.send_P(200, "text/html; charset=utf-8", RESTORE_PAGE);
    });
    server.on("/api/settings/restore", HTTP_GET, [&server,&restore]() {
        getRestoreSettings(server,restore);
    });
    server.on("/api/settings/restore", HTTP_POST, [&server,&restore,&ota]() {
        saveRestoreSettings(server,restore,ota);
    });
}
#endif
