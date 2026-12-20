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
        Serial.println("ArduinoOTA disabled: configure ota_config.h; browser OTA available");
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
bool OtaService::requestArm(bool web) {
    if (active() || (!web && !configured()) || !flashReady() || WiFi.status() != WL_CONNECTED ||
        !mqtt_.canPauseForOta()) return false;
    webMode_ = web;
    pending_ = true;
    state_ = "preparing";
    return true;
}
void OtaService::requestCancel() {
    if (active() && !rebootPending_) cancel_ = true;
}
unsigned OtaService::remainingSeconds() const {
    if (webStarted_ || rebootPending_) return 0;
    if (pending_) return WINDOW_MS / 1000UL;
    if (!listening_) return 0;
    const unsigned long elapsed = millis() - opened_;
    return elapsed >= WINDOW_MS ? 0 : (WINDOW_MS - elapsed + 999UL) / 1000UL;
}
void OtaService::close(const char* reason) {
    if (listening_) {
        if (!webMode_) ArduinoOTA.end();
        if (Update.isRunning()) Update.end(false);
        mqtt_.resumeAfterOta();
    }
    listening_ = pending_ = cancel_ = failed_ = false;
    webMode_ = webStarted_ = webEnded_ = rebootPending_ = false;
    state_ = reason;
    Serial.printf("OTA closed: %s\n", reason);
}
void OtaService::loop() {
    if (!active()) return;
    if (rebootPending_) {
        if (millis() - rebootAt_ >= 1000UL) ESP.restart();
        return;
    }
    // ESP8266WebServer handles each multipart request synchronously.
    // No final handler after a begun transfer means the request was interrupted.
    if (webMode_ && webStarted_ && !failed_) webAbort("upload_interrupted");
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
        if (!webMode_) ArduinoOTA.begin(false); // explicit IP, no mDNS on the low-flash lwIP build
        listening_ = true;
        opened_ = millis();
        state_ = webMode_ ? "waiting_web_upload" : "waiting_upload";
        Serial.printf("OTA open: mode=%s window=180s heap=%u max_block=%u\n",
            webMode_ ? "web" : "arduino",
            ESP.getFreeHeap(), ESP.getMaxFreeBlockSize());
    }
    if (failed_) { close(state_); return; }
    if (!remainingSeconds()) { close("expired"); return; }
    if (!webMode_) ArduinoOTA.handle();
    if (failed_) close(state_);
}

void OtaService::webAbort(const char* reason) {
    if (!webMode_ || !active() || rebootPending_) return;
    if (Update.isRunning()) Update.end(false); // final byte is withheld until commit
    failed_ = true;
    state_ = reason;
    Serial.printf("WEB OTA rejected: %s\n", reason);
}

bool OtaService::webStart(size_t size, uint32_t crc) {
    if (!webMode_ || !listening_ || failed_ || cancel_ || rebootPending_) return false;
    if (webStarted_ || !remainingSeconds() || WiFi.status() != WL_CONNECTED ||
        size < 4096 || size > ESP.getFreeSketchSpace() || !flashReady()) {
        webAbort("invalid_image"); return false;
    }
    if (!Update.begin(size, U_FLASH)) { webAbort("upload_error"); return false; }
    webStarted_ = true;
    expected_ = size;
    received_ = 0;
    expectedCrc_ = crc;
    crc_ = 0xffffffffUL;
    transferStarted_ = millis();
    state_ = "uploading";
    Serial.printf("WEB OTA started: %u bytes\n", static_cast<unsigned>(size));
    return true;
}

bool OtaService::webWrite(uint8_t* data, size_t size) {
    if (!webMode_ || !webStarted_ || failed_ || rebootPending_) return false;
    if (webEnded_ || millis() - transferStarted_ > 300000UL ||
        size > expected_ - received_ || (received_ == 0 && size && data[0] != 0xe9)) {
        webAbort("invalid_image"); return false;
    }
    if (!size) return true;
    for (size_t i = 0; i < size; ++i) {
        crc_ ^= data[i];
        for (unsigned bit = 0; bit < 8; ++bit)
            crc_ = (crc_ >> 1) ^ (0xedb88320UL & (0UL - (crc_ & 1)));
    }
    received_ += size;
    // A malformed request must never install already-received bytes.
    // Keep the staging image incomplete until the final HTTP handler.
    if (received_ == expected_) tail_ = data[--size];
    if (size && Update.write(data, size) != size) { webAbort("upload_error"); return false; }
    return true;
}

bool OtaService::webEnd() {
    if (!webMode_ || !webStarted_ || failed_ || rebootPending_) return false;
    if (webEnded_ || received_ != expected_ || (crc_ ^ 0xffffffffUL) != expectedCrc_) {
        webAbort("invalid_image"); return false;
    }
    webEnded_ = true;
    return true;
}

bool OtaService::webCommit() {
    if (!webMode_ || !webStarted_ || !webEnded_ || failed_ || rebootPending_) return false;
    if (Update.write(&tail_, 1) != 1 || !Update.end(false)) {
        webAbort("upload_error"); return false;
    }
    state_ = "complete";
    rebootPending_ = true;
    rebootAt_ = millis();
    Serial.println("WEB OTA verified; rebooting");
    return true;
}
