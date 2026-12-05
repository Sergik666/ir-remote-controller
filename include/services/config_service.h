#pragma once
#include <Arduino.h>

struct MqttConfig {
    bool enabled = false;
    String host = "mqtt.sergik666.net";
    uint16_t port = 8883;
    bool tls = true;
    String username, password, client_id, topic_prefix;
};

class ConfigService {
public:
    bool begin();
    bool save(const MqttConfig& config);
    const MqttConfig& mqtt() const { return mqtt_; }
private:
    MqttConfig mqtt_;
    bool mounted_ = false;
    static bool valid(const MqttConfig& config);
};
