#pragma once
#include "services/wifi_service.h"
#include "services/config_service.h"
#include "services/restore_service.h"
class MqttService {
public:
    MqttService(ConfigService&, IRService&, RestoreService&) {}
    void begin() { assert(webStarts == wifiStarts); ++mqttStarts; }
    void loop() {}
    const char* status() const { return "connected"; }
};
