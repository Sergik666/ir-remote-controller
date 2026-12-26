#if defined(IR_REMOTE_C3_LOCAL_OTA)
#include "platform/esp32c3_ota_web.h"
#include "platform/esp32c3_ota_page.h"
#include "firmware_version.h"
#include <ArduinoJson.h>
#include <esp_ota_ops.h>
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

bool webUploadAllowed(WebServer& server) {
    return strlen(SETTINGS_PASSWORD) >= 16 &&
        strcmp(SETTINGS_PASSWORD, "CHANGE_ME_BEFORE_BUILD") != 0 &&
        server.authenticate("admin", SETTINGS_PASSWORD) &&
        server.header("X-Settings-Request") == "1" &&
        server.header("Content-Type").startsWith("multipart/form-data");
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

void handleWebUpload(WebServer& server, OtaService& ota) {
    // Upload callbacks run before the POST completion handler: authenticate here too.
    if (!webUploadAllowed(server) || !ota.webMode()) return;
    HTTPUpload& upload = server.upload();
    switch (upload.status) {
    case UPLOAD_FILE_START: {
        uint32_t size, crc;
        if (upload.name != "firmware" || !upload.filename.endsWith(".bin") ||
            !parseUploadNumber(server.header("X-Firmware-Size"), 10, size) ||
            !parseUploadNumber(server.header("X-Firmware-CRC32"), 16, crc)) {
            ota.webAbort("invalid_image"); return;
        }
        if (!ota.webStart(size, crc)) ota.webAbort("invalid_image");
        break;
    }
    case UPLOAD_FILE_WRITE:
        ota.webWrite(upload.buf, upload.currentSize); break;
    case UPLOAD_FILE_END:
        ota.webEnd(); break;
    case UPLOAD_FILE_ABORTED:
        ota.webAbort("upload_interrupted"); break;
    }
}

void finishWebUpload(WebServer& server, OtaService& ota) {
    if (!authorize(server)) return;
    if (!webUploadAllowed(server)) {
        server.send(403, "text/plain", "Invalid upload headers"); return;
    }
    if (!ota.webCommit()) {
        ota.webAbort("invalid_image");
        server.send(400, "text/plain", "Firmware rejected; refresh status before retrying"); return;
    }
    server.send(200, "application/json", "{\"success\":true}");
}

void status(WebServer& server, OtaService& ota) {
    if (!authorize(server)) return;
    const auto* next = esp_ota_get_next_update_partition(nullptr);
    const auto* running = esp_ota_get_running_partition();
    JsonDocument d;
    d["firmware"] = FIRMWARE_VERSION;
    d["flash_real"] = ESP.getFlashChipSize();
    d["flash_configured"] = ESP.getFlashChipSize();
    d["sketch_size"] = ESP.getSketchSize();
    d["ota_free"] = next ? next->size : 0U;
    d["free_heap"] = ESP.getFreeHeap();
    d["max_block"] = ESP.getMaxAllocHeap();
    d["configured"] = false; // no ArduinoOTA listener
    d["flash_ready"] = ota.flashReady();
    d["active"] = ota.blocksControl();
    d["state"] = ota.blocksControl() && !ota.active() ? "remote_ota_busy" : ota.state();
    d["remaining_s"] = ota.remainingSeconds();
    d["running_partition"] = running ? running->label : "none";
    d["next_partition"] = next ? next->label : "none";
    String result;
    if (d.overflowed() || !serializeJson(d, result)) {
        server.send(503, "text/plain", "Insufficient memory"); return;
    }
    server.send(200, "application/json", result);
}
void changeWindow(WebServer& server, OtaService& ota, bool arm) {
    if (!authorize(server)) return;
    if (server.header("X-Settings-Request") != "1" ||
        !server.header("Content-Type").startsWith("application/json")) {
        server.send(403, "text/plain", "Invalid request headers"); return;
    }
    if (arm) {
        if (!ota.requestArm(true)) {
            server.send(409, "text/plain", "Cannot open OTA: check flash, Wi-Fi and pending commands"); return;
        }
    } else ota.requestCancel();
    server.send(202, "application/json", "{\"success\":true}");
}
} // namespace

void registerC3OtaWeb(WebServer& server, OtaService& ota) {
    server.on("/settings/ota", HTTP_GET, [&server]() {
        if (!authorize(server)) return;
        server.send_P(200, "text/html; charset=utf-8", C3_OTA_PAGE);
    });
    server.on("/api/settings/ota", HTTP_GET, [&server,&ota]() { status(server,ota); });
    server.on("/api/settings/ota/web/arm", HTTP_POST, [&server,&ota]() { changeWindow(server,ota,true); });
    server.on("/api/settings/ota/cancel", HTTP_POST, [&server,&ota]() { changeWindow(server,ota,false); });
    server.on("/api/settings/ota/web/upload", HTTP_POST,
        [&server,&ota]() { finishWebUpload(server,ota); },
        [&server,&ota]() { handleWebUpload(server,ota); });
}
#endif
