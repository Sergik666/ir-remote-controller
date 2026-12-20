#pragma once
#include <Arduino.h>
#include "services/mqtt_service.h"

class OtaService {
public:
    explicit OtaService(MqttService& mqtt) : mqtt_(mqtt) {}
    void begin();
    void loop();
    bool requestArm();
    void requestCancel();
    bool active() const { return pending_ || listening_; }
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
    unsigned long opened_ = 0;
    unsigned lastProgress_ = 101;
    const char* state_ = "idle";
    void close(const char* reason);
};
