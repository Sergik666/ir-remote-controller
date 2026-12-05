#pragma once
#include <ESP8266WebServer.h>
#include "services/ir_service.h"
#include "services/config_service.h"

class WebService {
public:
    explicit WebService(IRService& ir, ConfigService& config) : ir_(ir), config_(config), server_(80) {}
    void begin();
    void loop();
private:
    IRService& ir_;
    ConfigService& config_;
    ESP8266WebServer server_;
    bool authorizeSettings();
    void getSettings();
    void saveSettings();
    void handleSendCommand();
};
