#include <Arduino.h>
#include <limits.h>
#include "perf_diagnostics.h"
#include "services/ir_service.h"
#include "services/wifi_service.h"
#include "services/web_service.h"
#include "services/config_service.h"
#include "services/mqtt_service.h"
#include "services/restore_service.h"

constexpr uint16_t IR_SEND_PIN = 12;
#ifndef HEAP_DIAGNOSTICS_INTERVAL_MS
#define HEAP_DIAGNOSTICS_INTERVAL_MS 10000UL
#endif


IRService irService(IR_SEND_PIN);
WiFiService wifiService;
ConfigService configService;
MqttService mqttService(configService, irService);
RestoreService restoreService(irService);
WebService webService(irService, configService, mqttService, restoreService);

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
    irService.begin();
    bool fsReady = configService.begin();
    restoreService.begin(fsReady);
    wifiService.begin();
    webService.begin();
    mqttService.begin();
    Serial.printf("Config storage: %s; MQTT: %s\n", fsReady ? "ready" : "unavailable", configService.mqtt().enabled ? "enabled" : "disabled");
}

void loop() {
    restoreService.loop();
    IR_PERF_START(wifiStarted);
    wifiService.loop();
    PERF_REPORT(wifiStarted, "wifi", true);
    IR_PERF_START(httpStarted);
    webService.loop();
    PERF_REPORT(httpStarted, "http", true);
    IR_PERF_START(mqttStarted);
    // Prevent network/TLS stalls or incoming IR from interrupting boot restore.
    if (!restoreService.busy()) mqttService.loop();
    PERF_REPORT(mqttStarted, "mqtt", true);
    logNetworkHeap();
}
