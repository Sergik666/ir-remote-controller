#pragma once

#include <Arduino.h>
#include "services/ir_service.h"

constexpr uint8_t RESTORE_MAX_STEPS = 8;
struct RestoreStep {
    uint32_t code = 0;
    uint16_t delay_ms = 0; // Wait before this transmission.
};
struct RestorePlan {
    bool enabled = false;
    uint16_t boot_delay_ms = 5000;
    uint8_t count = 0;
    RestoreStep steps[RESTORE_MAX_STEPS] = {};
};

class RestoreService {
public:
    explicit RestoreService(IRService& ir) : ir_(ir) {}
    void begin(bool storageReady);
    void loop();
    bool save(const RestorePlan& plan);
    static bool decodeSteps(const char* encoded, size_t length, RestorePlan& plan);
    bool saveSteps(const RestorePlan& steps);
    bool configure(bool enabled, uint16_t bootDelayMs);
    bool clear();
    static bool encodeSteps(const RestorePlan& plan, char* encoded, size_t capacity);
    static bool valid(const RestorePlan& plan);
    const RestorePlan& plan() const { return plan_; }
    bool storageReady() const { return storageReady_; }
    const char* fileStatus() const { return fileStatus_; }
    const char* bootStatus() const { return bootStatus_; }
    uint8_t sent() const { return sent_; }
    uint8_t bootCount() const { return bootCount_; }
    uint32_t bootPowerCode() const { return bootPowerCode_; }
    bool busy() const { return busy_; }

private:
    IRService& ir_;
    RestorePlan plan_;
    bool storageReady_ = false;
    bool busy_ = false;
    uint8_t sent_ = 0;
    uint8_t bootCount_ = 0;
    uint32_t bootPowerCode_ = 0; // Last known ON/OFF actually transmitted during this boot.
    uint32_t due_ = 0;
    const char* fileStatus_ = "unavailable";
    const char* bootStatus_ = "not_started";
};
