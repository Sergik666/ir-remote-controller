#pragma once
#include <ESP8266WebServer.h>
#include "services/ir_service.h"
#include "services/config_service.h"
#include "services/mqtt_service.h"
#include "services/restore_service.h"

class WebService {
public:
    explicit WebService(IRService& ir, ConfigService& config, MqttService& mqtt, RestoreService& restore) : ir_(ir), config_(config), mqtt_(mqtt), restore_(restore), server_(80) {}
    void begin();
    void loop();
private:
    IRService& ir_;
    ConfigService& config_;
    MqttService& mqtt_;
    RestoreService& restore_;
    ESP8266WebServer server_;
    void getMqttStatus();
    bool authorizeSettings();
    void getSettings();
    void saveSettings();
    void handleSendCommand();
    void getRestoreSettings();
    void saveRestoreSettings();
};
