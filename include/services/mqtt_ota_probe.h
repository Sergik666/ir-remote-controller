#pragma once
#include <stdint.h>
#include <stddef.h>
#include <string.h>
#include <stdio.h>
#include <bearssl/bearssl.h>

// Read-only diagnostic. No filesystem, updater, IR or network calls.
class MqttOtaProbe {
public:
    static constexpr size_t BLOCK = 240;
    bool active() const { return active_; }
    bool pending() const { return pending_; }
    uint32_t received() const { return received_; }
    bool verified() const { return verified_; }
    void reset() { active_ = pending_ = false; lastId_[0] = 0; }
    void expire(uint32_t now) { if (active_ && uint32_t(now - touched_) >= 30000) reset(); }
    void receive(const char* p, size_t n, uint32_t now, bool allowed);
    bool reply(char* out, size_t n);
private:
    bool active_ = false, pending_ = false, success_ = false, verified_ = false, begin_ = false;
    char job_[33] = {}, lastId_[33] = {};
    uint32_t size_ = 0, received_ = 0, touched_ = 0;
    uint8_t expected_[32] = {};
    br_sha256_context hash_;
};
