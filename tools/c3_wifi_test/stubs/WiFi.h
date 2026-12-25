#pragma once
#include <Arduino.h>
#include <cassert>
#include <functional>
#include <vector>
enum { WIFI_STA=1, WL_CONNECTED=3, WL_DISCONNECTED=6, WIFI_POWER_8_5dBm=34 };
enum WiFiEvent_t { ARDUINO_EVENT_WIFI_STA_DISCONNECTED };
struct WiFiEventInfo_t { struct { unsigned reason; } wifi_sta_disconnected; };
struct WiFiStub {
    struct Network { std::string ssid; int rssi, channel, auth; };
    std::vector<Network> networks = {{"test", -80, 1, 3}, {"other", -30, 11, 3}, {"test", -55, 6, 4}};
    std::function<void(WiFiEvent_t, WiFiEventInfo_t)> callback;
    int state = WL_DISCONNECTED, begins = 0, scans = 0, disconnects = 0;
    bool connecting = false, autoReconnect = true;
    int txPowerCalls = 0;
    bool setTxPower(int power) { assert(connecting && power == WIFI_POWER_8_5dBm); ++txPowerCalls; return true; }
    void persistent(bool value) { assert(!value); }
    void mode(int value) { assert(value == WIFI_STA); }
    bool setSleep(bool value) { return !value; }
    void setAutoReconnect(bool value) { autoReconnect = value; }
    void onEvent(std::function<void(WiFiEvent_t,WiFiEventInfo_t)> fn, WiFiEvent_t) { callback = fn; }
    std::string macAddress() { return "00:00:00:00:00:01"; }
    int scanNetworks(bool async, bool hidden) { assert(!async && hidden && !connecting); ++scans; return networks.size(); }
    std::string SSID(uint8_t i) { return networks.at(i).ssid; }
    int RSSI(uint8_t i) { return networks.at(i).rssi; }
    int channel(uint8_t i) { return networks.at(i).channel; }
    int encryptionType(uint8_t i) { return networks.at(i).auth; }
    void scanDelete() {}
    void begin(const char*,const char*) { assert(!connecting); connecting=true; ++begins; }
    int status() const { return state; }
    std::string localIP() { return "192.0.2.1"; }
    void disconnect(bool off,bool erase) { assert(!off && !erase); ++disconnects; connecting=false; }
    void fail(unsigned reason) { state=WL_DISCONNECTED; connecting=false; callback(ARDUINO_EVENT_WIFI_STA_DISCONNECTED,{{reason}}); }
    void connect() { state=WL_CONNECTED; connecting=false; }
};
extern WiFiStub WiFi;
