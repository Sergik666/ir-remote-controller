#pragma once
#include <Arduino.h>
#if defined(ARDUINO_ARCH_ESP32)
#include <esp_system.h>
#elif defined(ARDUINO_ARCH_ESP8266)
extern "C" {
#include <user_interface.h>
}
#endif

// Stable, short telemetry values. A software reset may be intentional (OTA,
// restart button); power-on alone does not prove an outage.
inline const char* controllerResetReason() {
#if defined(ARDUINO_ARCH_ESP32)
    switch (esp_reset_reason()) {
        case ESP_RST_POWERON: return "power_on";
        case ESP_RST_SW: return "software";
        case ESP_RST_BROWNOUT: return "brownout";
        case ESP_RST_PANIC: return "panic";
        case ESP_RST_INT_WDT:
        case ESP_RST_TASK_WDT:
        case ESP_RST_WDT: return "watchdog";
        case ESP_RST_EXT: return "external";
        case ESP_RST_DEEPSLEEP: return "deep_sleep";
        default: return "unknown";
    }
#elif defined(ARDUINO_ARCH_ESP8266)
    const auto* info = ESP.getResetInfoPtr();
    if (!info) return "unknown";
    switch (info->reason) {
        case REASON_DEFAULT_RST: return "power_on";
        case REASON_WDT_RST:
        case REASON_SOFT_WDT_RST: return "watchdog";
        case REASON_EXCEPTION_RST: return "panic";
        case REASON_SOFT_RESTART: return "software";
        case REASON_DEEP_SLEEP_AWAKE: return "deep_sleep";
        case REASON_EXT_SYS_RST: return "external";
        default: return "unknown";
    }
#else
    return "unknown";
#endif
}
