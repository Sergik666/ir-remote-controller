#pragma once
#include <Arduino.h>
#include <ESP8266WiFi.h>
#include <WiFiClientSecureBearSSL.h>
#include <MQTT.h>
#include "services/config_service.h"
#include "services/ota_probe.h"
#include "services/ir_service.h"
#include "services/restore_service.h"

class MqttService {
public:
    MqttService(ConfigService& config, IRService& ir, RestoreService& restore) : config_(config), ir_(ir), restore_(restore) {}
    void begin();
    void loop();
    const char* status();
    bool canPauseForOta() const { return count_ == 0 && errorCount_ == 0 && !restorePending_; }
    bool pauseForOta();
    void resumeAfterOta();
    bool isConnected() { return mqtt_.connected(); }
private:
    ConfigService& config_;
    IRService& ir_;
    RestoreService& restore_;
    RestorePlan pendingRestore_;
    bool restorePending_ = false;
    OtaProbeRequest probe_;
    bool probePending_ = false, probeReady_ = false;
    char lastProbeId_[33] = {};
    const char* lastProbeResult_ = "";
    uint32_t lastProbeBytes_ = 0;
    void executeProbe();
    MqttConfig active_;
    BearSSL::WiFiClientSecure transport_;
    MQTTClient mqtt_{512};
    bool pausedForOta_ = false;
    bool configured_ = false;
    bool attempted_ = false;
    bool ntpStarted_ = false;
    bool waitingLogged_ = false;
    unsigned long nextAttempt_ = 0;
    unsigned long retryMs_ = 5000;

    enum class Reply { None, Pong, UnknownAction, InvalidAction, SendIr, InvalidProtocol, InvalidCode, InvalidBits, SaveRestore, GetRestore, ConfigureRestore, ClearRestore, InvalidRestore, RestoreBusy, OtaProbe, InvalidProbe, ProbeBusy };
    struct Command { char id[65]; Reply reply; uint32_t code; unsigned long queuedAt; };
#ifndef MQTT_COMMAND_QUEUE_SIZE
#define MQTT_COMMAND_QUEUE_SIZE 8
#endif
    static_assert(MQTT_COMMAND_QUEUE_SIZE >= 1 && MQTT_COMMAND_QUEUE_SIZE <= 16, "Invalid queue size");
    Command queue_[MQTT_COMMAND_QUEUE_SIZE] = {};
    size_t head_ = 0, count_ = 0;
    uint32_t accepted_ = 0, executed_ = 0, duplicates_ = 0, dropped_ = 0;
#ifndef MQTT_ERROR_QUEUE_SIZE
#define MQTT_ERROR_QUEUE_SIZE 24
#endif
    static_assert(MQTT_ERROR_QUEUE_SIZE >= 1 && MQTT_ERROR_QUEUE_SIZE <= 32, "Invalid error queue size");
    struct Rejected { char id[65]; };
    Rejected errors_[MQTT_ERROR_QUEUE_SIZE] = {};
    size_t errorHead_ = 0, errorCount_ = 0;
    uint32_t rejected_ = 0, errorReplies_ = 0, lostErrorReplies_ = 0;
    bool preferError_ = false;
    bool publishQueueFull();
    void logQueueStats();
    struct SentCommand { char id[65]; uint32_t code; bool restore; };
    static constexpr size_t CACHE_SIZE = 8;
    SentCommand sent_[CACHE_SIZE] = {};
    size_t nextSent_ = 0;
    void handleMessage(String& topic, String& payload);
    bool publishReply();
    void disconnect(bool graceful = false);
    bool publishOnline();
    void scheduleRetry();
    bool configChanged(const MqttConfig& c) const;
};
