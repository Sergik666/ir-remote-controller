#pragma once
#include "services/mqtt_service.h"
class WebService {
public:
    WebService(IRService&, ConfigService&, MqttService&, RestoreService&) {}
    void begin() { assert(WiFi.currentMode == 1); ++webStarts; }
    void loop() {}
};
