#pragma once
#include <stdint.h>
#include <stddef.h>
#include <string.h>
#include <stdio.h>
#if defined(IR_REMOTE_C3_REMOTE_OTA)
#include <mbedtls/sha256.h>
#else
#include <bearssl/bearssl.h>
#endif

// An optional writer stages U_FLASH only; no filesystem updates.
struct MqttOtaWriter {
    virtual bool begin(uint32_t size) = 0;
    virtual bool write(uint8_t* data, size_t size) = 0;
    virtual void cancel() = 0;
    virtual bool finish() = 0;
};

// Streaming SHA-256, with explicit two-phase firmware installation.
class MqttOtaProbe {
public:
    static constexpr size_t BLOCK = 240;
#if defined(IR_REMOTE_C3_REMOTE_OTA)
    static constexpr uint32_t MAX_IMAGE = 1310720;
    static constexpr size_t FAST_BLOCK = 600;
    explicit MqttOtaProbe(MqttOtaWriter* writer = nullptr) : writer_(writer) { mbedtls_sha256_init(&hash_); }
    ~MqttOtaProbe() { mbedtls_sha256_free(&hash_); }
    MqttOtaProbe(const MqttOtaProbe&) = delete;
    MqttOtaProbe& operator=(const MqttOtaProbe&) = delete;
#else
    explicit MqttOtaProbe(MqttOtaWriter* writer = nullptr) : writer_(writer) {}
#endif
    bool busy() const { return active_ || (install_ && verified_) || reboot_; }
    bool rebootRequested() const { return reboot_; }
    bool installing() const { return install_; }
    bool active() const { return active_; }
    bool pending() const { return pending_; }
    uint32_t received() const { return received_; }
    bool verified() const { return verified_; }
    void reset() {
        if (install_ && !reboot_ && writer_) writer_->cancel();
        active_ = pending_ = verified_ = install_ = reboot_ = false;
        lastId_[0] = job_[0] = 0;
    }
    void expire(uint32_t now) { if (!reboot_ && job_[0] && uint32_t(now - touched_) >= 30000) reset(); }
    void receive(const char* p, size_t n, uint32_t now, bool allowed);
    bool reply(char* out, size_t n);
private:
    bool active_ = false, pending_ = false, success_ = false, verified_ = false;
    bool replyVerified_ = false;
    MqttOtaWriter* writer_;
    bool install_ = false, reboot_ = false;
    uint8_t lastByte_ = 0;
    char action_ = 'B';
    uint32_t replyReceived_ = 0;
    bool append(const char* data, size_t len, uint32_t now);
    char job_[33] = {}, lastId_[33] = {};
    uint32_t size_ = 0, received_ = 0, touched_ = 0;
    uint8_t expected_[32] = {};
#if defined(IR_REMOTE_C3_REMOTE_OTA)
    size_t block_ = BLOCK;
    mbedtls_sha256_context hash_;
#else
    br_sha256_context hash_;
#endif
};
