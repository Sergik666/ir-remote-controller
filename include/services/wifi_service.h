#pragma once

#include <Arduino.h>
#if defined(ARDUINO_ARCH_ESP32)
#include <WiFi.h>
#else
#include <ESP8266WiFi.h>
#endif

class WiFiService {
public:
    void begin();
    void loop();
    bool isConnected() const;

private:
#if defined(ARDUINO_ARCH_ESP32)
    int lastStatus_ = -1;
    bool retryWaiting_ = false;
    unsigned long lastDiagnostic_ = 0;
    unsigned attempt_ = 0;
    int scanCount_ = -1, matches_ = 0, bestAuth_ = -1, bestChannel_ = 0;
    long bestRssi_ = -127;
    void startAttempt();
    void reportDiagnostic() const;
    static constexpr unsigned long ATTEMPT_MS = 60000UL;
    static constexpr unsigned long RETRY_SETTLE_MS = 1500UL;
#else
    WiFiEventHandler connectedHandler;
    WiFiEventHandler disconnectedHandler;
#endif

    unsigned long lastReconnectAttempt = 0;

    static constexpr unsigned long RECONNECT_INTERVAL = 120000UL;
};
