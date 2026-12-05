#pragma once
#include <Arduino.h>
#include <ESP8266WiFi.h>
#include <WiFiClientSecureBearSSL.h>
#include <MQTT.h>
#include "services/config_service.h"

class MqttService {
public:
    explicit MqttService(ConfigService& config) : config_(config) {}
    void begin();
    void loop();
    bool isConnected() { return mqtt_.connected(); }
private:
    ConfigService& config_;
    MqttConfig active_;
    BearSSL::WiFiClientSecure transport_;
    MQTTClient mqtt_{512};
    bool configured_ = false;
    bool ntpStarted_ = false;
    bool waitingLogged_ = false;
    unsigned long nextAttempt_ = 0;
    unsigned long retryMs_ = 5000;
    char pendingId_[65] = {};
    enum class Reply { None, Pong, UnknownAction, InvalidAction };
    Reply pendingReply_ = Reply::None;
    void handleMessage(String& topic, String& payload);
    bool publishReply();
    void disconnect(bool graceful = false);
    bool publishOnline();
    void scheduleRetry();
    bool configChanged(const MqttConfig& c) const;
};
