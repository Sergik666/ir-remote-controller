#pragma once
#include <ESP8266WebServer.h>
#include "services/ir_service.h"

class WebService {
public:
    explicit WebService(IRService& ir) : ir_(ir), server_(80) {}
    void begin();
    void loop();
private:
    IRService& ir_;
    ESP8266WebServer server_;
    void handleSendCommand();
};
