#include <Arduino.h>
#include "services/ir_service.h"
#include "services/wifi_service.h"
#include "services/web_service.h"

constexpr uint16_t IR_SEND_PIN = 12;

IRService irService(IR_SEND_PIN);
WiFiService wifiService;
WebService webService(irService);

void setup() {
    Serial.begin(115200);

    irService.begin();
    wifiService.begin();
    webService.begin();
}

void loop() {
    wifiService.loop();
    webService.loop();
}
