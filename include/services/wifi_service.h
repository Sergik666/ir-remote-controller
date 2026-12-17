#pragma once

#include <Arduino.h>
#include <ESP8266WiFi.h>

class WiFiService {
public:
    void begin();
    void loop();
    bool isConnected() const;

private:
    WiFiEventHandler connectedHandler;
    WiFiEventHandler disconnectedHandler;

    unsigned long lastReconnectAttempt = 0;

    static constexpr unsigned long RECONNECT_INTERVAL = 120000UL;
};
