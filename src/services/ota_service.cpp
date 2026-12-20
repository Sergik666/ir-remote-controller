#include "services/ota_service.h"
#include "firmware_version.h"
#include <ArduinoOTA.h>
#include <Updater.h>
#include <cstring>
#if __has_include("ota_config.h")
#include "ota_config.h"
#else
#include "ota_config.example.h"
#endif

bool OtaService::configured() const {
    return strlen(OTA_PASSWORD) >= 16 && strcmp(OTA_PASSWORD, "CHANGE_ME_BEFORE_BUILD") != 0;
}
bool OtaService::flashReady() const {
    return ESP.getFlashChipRealSize() >= ESP.getFlashChipSize() &&
           ESP.getFreeSketchSpace() >= ESP.getSketchSize();
}
void OtaService::logFlash() {
    Serial.printf("FLASH firmware=%s real=%u configured=%u sketch=%u ota_free=%u heap=%u max_block=%u\n",
        FIRMWARE_VERSION, ESP.getFlashChipRealSize(), ESP.getFlashChipSize(),
        ESP.getSketchSize(), ESP.getFreeSketchSpace(), ESP.getFreeHeap(), ESP.getMaxFreeBlockSize());
}
void OtaService::begin() {
    logFlash();
    if (!configured()) {
        state_ = "password_not_configured";
        Serial.println("OTA disabled: configure ota_config.h");
        return;
    }
    ArduinoOTA.setPort(8266);
    ArduinoOTA.setPassword(OTA_PASSWORD);
    ArduinoOTA.onStart([this]() {
        // ArduinoOTA calls onStart after Update.begin and before receiving bytes.
        // Reject filesystem updates before any bytes are written.
        if (ArduinoOTA.getCommand() != U_FLASH) {
            Update.end(false);
            failed_ = true;
            state_ = "filesystem_rejected";
            Serial.println("OTA rejected: firmware only");
            return;
        }
        state_ = "uploading";
        lastProgress_ = 101;
        Serial.println("OTA firmware upload started");
    });
    ArduinoOTA.onProgress([this](unsigned progress, unsigned total) {
        if (failed_ || !total) return;
        const unsigned percent = (progress * 100UL) / total;
        const unsigned bucket = percent / 10;
        if (bucket == lastProgress_) return;
        lastProgress_ = bucket;
        Serial.printf("OTA progress %u%% (%u/%u)\n", percent, progress, total);
    });
    ArduinoOTA.onError([this](ota_error_t error) {
        failed_ = true;
        if (strcmp(state_, "filesystem_rejected") != 0) state_ = "upload_error";
        Serial.printf("OTA error: %u\n", static_cast<unsigned>(error));
        if (error == OTA_CONNECT_ERROR || error == OTA_RECEIVE_ERROR) {
            if (Update.isRunning()) Update.end(false);
        }
        // Do not stop the UDP server from inside its own callback.
    });
    ArduinoOTA.onEnd([this]() {
        state_ = "complete";
        Serial.println("OTA firmware verified by updater; rebooting");
        Serial.flush();
    });
    Serial.println("OTA ready; listener closed");
}
bool OtaService::requestArm() {
    if (active() || !configured() || !flashReady() || WiFi.status() != WL_CONNECTED ||
        !mqtt_.canPauseForOta()) return false;
    pending_ = true;
    state_ = "preparing";
    return true;
}
void OtaService::requestCancel() {
    if (active()) cancel_ = true;
}
unsigned OtaService::remainingSeconds() const {
    if (pending_) return WINDOW_MS / 1000UL;
    if (!listening_) return 0;
    const unsigned long elapsed = millis() - opened_;
    return elapsed >= WINDOW_MS ? 0 : (WINDOW_MS - elapsed + 999UL) / 1000UL;
}
void OtaService::close(const char* reason) {
    if (listening_) {
        ArduinoOTA.end();
        if (Update.isRunning()) Update.end(false);
        mqtt_.resumeAfterOta();
    }
    listening_ = pending_ = cancel_ = failed_ = false;
    state_ = reason;
    Serial.printf("OTA closed: %s\n", reason);
}
void OtaService::loop() {
    if (!active()) return;
    if (cancel_) { close("cancelled"); return; }
    if (WiFi.status() != WL_CONNECTED) { close("wifi_lost"); return; }
    if (pending_) {
        pending_ = false;
        if (!mqtt_.pauseForOta()) {
            close("mqtt_busy");
            return;
        }
        // The existing MQTT buffers are freed before ArduinoOTA has to allocate.
        if (ESP.getFreeHeap() < 12000 || ESP.getMaxFreeBlockSize() < 8192) {
            mqtt_.resumeAfterOta();
            close("insufficient_heap");
            return;
        }
        failed_ = false;
        ArduinoOTA.begin(false); // explicit IP, no mDNS on the low-flash lwIP build
        listening_ = true;
        opened_ = millis();
        state_ = "waiting_upload";
        Serial.printf("OTA open: port=8266 window=180s heap=%u max_block=%u\n",
            ESP.getFreeHeap(), ESP.getMaxFreeBlockSize());
    }
    if (failed_) { close(state_); return; }
    if (!remainingSeconds()) { close("expired"); return; }
    ArduinoOTA.handle();
    if (failed_) close(state_);
}
