#include "services/ota_service.h"
#include "firmware_version.h"
#if defined(IR_REMOTE_C3_LOCAL_OTA)
#include <Update.h>
#include <esp_ota_ops.h>
#else
#include <ArduinoOTA.h>
#include <Updater.h>
#endif
#include <cstring>
#if !defined(IR_REMOTE_C3_LOCAL_OTA)
#if __has_include("ota_config.h")
#include "ota_config.h"
#else
#include "ota_config.example.h"
#endif
#endif

bool OtaService::configured() const {
#if defined(IR_REMOTE_C3_LOCAL_OTA)
    return false; // ArduinoOTA not exposed on C3 at this stage.
#else
    return strlen(OTA_PASSWORD) >= 16 && strcmp(OTA_PASSWORD, "CHANGE_ME_BEFORE_BUILD") != 0;
#endif
}
bool OtaService::flashReady() const {
#if defined(IR_REMOTE_C3_LOCAL_OTA)
    const auto* next = esp_ota_get_next_update_partition(nullptr);
    return next && next != esp_ota_get_running_partition() && next->size >= ESP.getSketchSize();
#else
    return ESP.getFlashChipRealSize() >= ESP.getFlashChipSize() &&
           ESP.getFreeSketchSpace() >= ESP.getSketchSize();
#endif
}
void OtaService::logFlash() {
#if defined(IR_REMOTE_C3_LOCAL_OTA)
    const auto* running = esp_ota_get_running_partition();
    const auto* next = esp_ota_get_next_update_partition(nullptr);
    Serial.printf("C3 FLASH firmware=%s running=%s next=%s ota_free=%u heap=%u\n",
        FIRMWARE_VERSION, running ? running->label : "none", next ? next->label : "none",
        next ? (unsigned)next->size : 0U, (unsigned)ESP.getFreeHeap());
#else
    Serial.printf("FLASH firmware=%s real=%u configured=%u sketch=%u ota_free=%u heap=%u max_block=%u\n",
        FIRMWARE_VERSION, ESP.getFlashChipRealSize(), ESP.getFlashChipSize(),
        ESP.getSketchSize(), ESP.getFreeSketchSpace(), ESP.getFreeHeap(), ESP.getMaxFreeBlockSize());
#endif
}
void OtaService::begin() {
    logFlash();
#if defined(IR_REMOTE_C3_LOCAL_OTA)
    Serial.println("C3 browser OTA ready; listener closed");
#else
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
#endif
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
#if defined(IR_REMOTE_C3_LOCAL_OTA)
        if (Update.isRunning()) Update.abort();
#else
        if (!webMode_) ArduinoOTA.end();
        if (Update.isRunning()) Update.end(false);
#endif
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
#if defined(IR_REMOTE_C3_LOCAL_OTA)
        if (ESP.getFreeHeap() < 12000 || ESP.getMaxAllocHeap() < 8192) {
#else
        if (ESP.getFreeHeap() < 12000 || ESP.getMaxFreeBlockSize() < 8192) {
#endif
            mqtt_.resumeAfterOta();
            close("insufficient_heap");
            return;
        }
        failed_ = false;
#if !defined(IR_REMOTE_C3_LOCAL_OTA)
        if (!webMode_) ArduinoOTA.begin(false); // explicit IP, no mDNS on the low-flash lwIP build
#endif
        listening_ = true;
        opened_ = millis();
        state_ = webMode_ ? "waiting_web_upload" : "waiting_upload";
        Serial.printf("OTA open: mode=%s window=180s heap=%u max_block=%u\n",
            webMode_ ? "web" : "arduino",
#if defined(IR_REMOTE_C3_LOCAL_OTA)
            (unsigned)ESP.getFreeHeap(), (unsigned)ESP.getMaxAllocHeap());
#else
            ESP.getFreeHeap(), ESP.getMaxFreeBlockSize());
#endif
    }
    if (failed_) { close(state_); return; }
    if (!remainingSeconds()) { close("expired"); return; }
#if !defined(IR_REMOTE_C3_LOCAL_OTA)
    if (!webMode_) ArduinoOTA.handle();
#endif
    if (failed_) close(state_);
}

void OtaService::webAbort(const char* reason) {
    if (!webMode_ || !active() || rebootPending_) return;
#if defined(IR_REMOTE_C3_LOCAL_OTA)
    if (Update.isRunning()) Update.abort();
#else
    if (Update.isRunning()) Update.end(false); // final byte is withheld until commit
#endif
    failed_ = true;
    state_ = reason;
    Serial.printf("WEB OTA rejected: %s\n", reason);
}

bool OtaService::webStart(size_t size, uint32_t crc) {
    if (!webMode_ || !listening_ || failed_ || cancel_ || rebootPending_) return false;
    if (webStarted_ || !remainingSeconds() || WiFi.status() != WL_CONNECTED ||
#if defined(IR_REMOTE_C3_LOCAL_OTA)
        size < 4096 || !flashReady() || size > esp_ota_get_next_update_partition(nullptr)->size) {
#else
        size < 4096 || size > ESP.getFreeSketchSpace() || !flashReady()) {
#endif
        webAbort("invalid_image"); return false;
    }
    if (!Update.begin(size, U_FLASH)) { webAbort("upload_error"); return false; }
    webStarted_ = true;
    expected_ = size;
    received_ = 0;
#if defined(IR_REMOTE_C3_LOCAL_OTA)
    headerReceived_ = 0;
#endif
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
#if defined(IR_REMOTE_C3_LOCAL_OTA)
    // Collect the complete image/app descriptor prefix even across multipart chunks.
    // C3 chip ID 5 at byte 12; application descriptor magic 0xABCD5432 at byte 32.
    if (headerReceived_ < sizeof(imageHeader_)) {
        const size_t missing = sizeof(imageHeader_) - headerReceived_;
        const size_t take = size < missing ? size : missing;
        memcpy(imageHeader_ + headerReceived_, data, take);
        headerReceived_ += take; data += take; size -= take;
        if (headerReceived_ < sizeof(imageHeader_)) return true;
        if (imageHeader_[0] != 0xe9 || imageHeader_[12] != 5 || imageHeader_[13] != 0 ||
            imageHeader_[32] != 0x32 || imageHeader_[33] != 0x54 ||
            imageHeader_[34] != 0xcd || imageHeader_[35] != 0xab) {
            webAbort("invalid_image"); return false;
        }
        if (Update.write(imageHeader_, sizeof(imageHeader_)) != sizeof(imageHeader_)) {
            webAbort("upload_error"); return false;
        }
    }
#endif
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
