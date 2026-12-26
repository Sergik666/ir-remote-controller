#pragma once
#include <Arduino.h>
#include "services/mqtt_service.h"

class OtaService {
public:
    explicit OtaService(MqttService& mqtt) : mqtt_(mqtt) {}
    void begin();
    void loop();
    bool requestArm(bool web = false);
    bool webStart(size_t size, uint32_t crc);
    bool webWrite(uint8_t* data, size_t size);
    bool webEnd();
    bool webCommit();
    void webAbort(const char* reason);
    bool webMode() const { return webMode_; }
    void requestCancel();
    bool active() const { return pending_ || listening_; }
#if defined(IR_REMOTE_C3_REMOTE_OTA)
    bool blocksControl() const { return active() || mqtt_.remoteOtaBusy(); }
#else
    bool blocksControl() const { return active(); }
#endif
    bool configured() const;
    bool flashReady() const;
    unsigned remainingSeconds() const;
    const char* state() const { return state_; }
    static void logFlash();
    static constexpr unsigned long WINDOW_MS = 180000UL;
private:
    MqttService& mqtt_;
    bool pending_ = false;
    bool listening_ = false;
    bool cancel_ = false;
    bool failed_ = false;
    bool webMode_ = false, webStarted_ = false, webEnded_ = false, rebootPending_ = false;
    size_t expected_ = 0, received_ = 0;
    uint32_t crc_ = 0, expectedCrc_ = 0;
    uint8_t tail_ = 0;
#if defined(IR_REMOTE_C3_LOCAL_OTA)
    uint8_t imageHeader_[36] = {};
    size_t headerReceived_ = 0;
#endif
    unsigned long transferStarted_ = 0, rebootAt_ = 0;
    unsigned long opened_ = 0;
    unsigned lastProgress_ = 101;
    const char* state_ = "idle";
    void close(const char* reason);
};
