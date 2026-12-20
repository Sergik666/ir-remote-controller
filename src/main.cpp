#include <Arduino.h>
#include <limits.h>
#include "perf_diagnostics.h"
#include "services/ir_service.h"
#include "services/wifi_service.h"
#include "services/web_service.h"
#include "services/config_service.h"
#include "services/mqtt_service.h"
#include "services/restore_service.h"
#include "services/ota_service.h"

constexpr uint16_t IR_SEND_PIN = 12;
#ifndef HEAP_DIAGNOSTICS_INTERVAL_MS
#define HEAP_DIAGNOSTICS_INTERVAL_MS 10000UL
#endif


IRService irService(IR_SEND_PIN);
WiFiService wifiService;
ConfigService configService;
RestoreService restoreService(irService);
MqttService mqttService(configService, irService, restoreService);
OtaService otaService(mqttService);
WebService webService(irService, configService, mqttService, restoreService, otaService);

static void logNetworkHeap() {
    static unsigned long last = 0;
    static unsigned int minimum = UINT_MAX;
    const unsigned int heap = ESP.getFreeHeap();
    if (heap < minimum) minimum = heap;
    const unsigned long now = millis();
    if (now - last < HEAP_DIAGNOSTICS_INTERVAL_MS) return;
    last = now;
    const bool wifi = WiFi.status() == WL_CONNECTED;
    Serial.printf("NET uptime=%lu mqtt=%s wifi=%d rssi=%ld heap=%u min_sample=%u max_block=%u fragmentation=%u%%\n",
        now / 1000UL, mqttService.status(), static_cast<int>(WiFi.status()),
        wifi ? static_cast<long>(WiFi.RSSI()) : 0L, heap, minimum,
        static_cast<unsigned>(ESP.getMaxFreeBlockSize()),
        static_cast<unsigned>(ESP.getHeapFragmentation()));
    minimum = heap;
}

void setup() {
    Serial.begin(115200);
    Serial.printf("BOOT reset: %s; ESP8266 core: %s\n",
        ESP.getResetReason().c_str(), ESP.getCoreVersion().c_str());
    irService.begin();
    // ESP8266 Arduino core 3.x leaves WiFi off at boot by default.
    // Do not touch the radio until the existing WiFiService::begin().
    bool fsReady = configService.begin();
    restoreService.begin(fsReady);
    if (restoreService.busy()) {
        Serial.println("RESTORE network startup deferred");
        // The validated plan bounds this phase to 30 s boot wait + 8 s
        // step delays + IR transmissions. Yield to the ESP8266 watchdog.
        while (restoreService.busy()) {
            restoreService.loop();
            delay(1);
        }
    }
    // No WiFi, HTTP, NTP or MQTT startup before the final IR step.
    wifiService.begin();
    webService.begin();
    mqttService.begin();
    otaService.begin();
    Serial.printf("Config storage: %s; MQTT: %s\n", fsReady ? "ready" : "unavailable", configService.mqtt().enabled ? "enabled" : "disabled");
}

void loop() {
    IR_PERF_START(wifiStarted);
    wifiService.loop();
    PERF_REPORT(wifiStarted, "wifi", true);
    IR_PERF_START(httpStarted);
    webService.loop();
    PERF_REPORT(httpStarted, "http", true);
    otaService.loop();
    IR_PERF_START(mqttStarted);
    mqttService.loop();
    PERF_REPORT(mqttStarted, "mqtt", true);
    logNetworkHeap();
}
