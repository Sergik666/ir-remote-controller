#pragma once
#include <Arduino.h>
#include <cassert>
constexpr int WIFI_OFF = 0;
constexpr int WL_CONNECTED = 3;
struct BootWiFi {
    bool persisted = false;
    int currentMode = WIFI_OFF;
    unsigned radioCalls = 0;
    void persistent(bool value) { ++radioCalls; persisted = value; }
    bool mode(int value) { ++radioCalls; currentMode = value; return true; }
    int status() const { return currentMode ? WL_CONNECTED : 0; }
    long RSSI() const { return -70; }
};
extern BootWiFi WiFi;
extern unsigned wifiStarts, webStarts, mqttStarts;
extern uint32_t networkStartTime;
class WiFiService {
public:
    void begin() {
        assert(WiFi.radioCalls == 0 && WiFi.currentMode == WIFI_OFF);
        ++wifiStarts; networkStartTime = testClock;
        WiFi.persistent(false); WiFi.mode(1);
    }
    void loop() {}
};
