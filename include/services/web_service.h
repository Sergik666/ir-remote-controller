#pragma once
#include <ESP8266WebServer.h>
#include "services/ir_service.h"
#include "services/config_service.h"
#include "services/mqtt_service.h"

class WebService {
public:
    explicit WebService(IRService& ir, ConfigService& config, MqttService& mqtt) : ir_(ir), config_(config), mqtt_(mqtt), server_(80) {}
    void begin();
    void loop();
private:
    IRService& ir_;
    ConfigService& config_;
    MqttService& mqtt_;
    ESP8266WebServer server_;
    void getMqttStatus();
    bool authorizeSettings();
    void getSettings();
    void saveSettings();
    void handleSendCommand();
};
