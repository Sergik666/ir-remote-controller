#pragma once
#include "services/mqtt_service.h"
class OtaService {
public:
    explicit OtaService(MqttService&) {}
    void begin() { assert(mqttStarts == wifiStarts); }
    void loop() {}
};
