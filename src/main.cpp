#include <Arduino.h>
#include "perf_diagnostics.h"
#include "services/ir_service.h"
#include "services/wifi_service.h"
#include "services/web_service.h"
#include "services/config_service.h"
#include "services/mqtt_service.h"

constexpr uint16_t IR_SEND_PIN = 12;

IRService irService(IR_SEND_PIN);
WiFiService wifiService;
ConfigService configService;
WebService webService(irService, configService);
MqttService mqttService(configService, irService);

void setup() {
    Serial.begin(115200);
    irService.begin();
    bool fsReady = configService.begin();
    wifiService.begin();
    webService.begin();
    mqttService.begin();
    Serial.printf("Config storage: %s; MQTT: %s\n", fsReady ? "ready" : "unavailable", configService.mqtt().enabled ? "enabled" : "disabled");
}

void loop() {
    IR_PERF_START(wifiStarted);
    wifiService.loop();
    PERF_REPORT(wifiStarted, "wifi", true);
    IR_PERF_START(httpStarted);
    webService.loop();
    PERF_REPORT(httpStarted, "http", true);
    IR_PERF_START(mqttStarted);
    mqttService.loop();
    PERF_REPORT(mqttStarted, "mqtt", true);
}
