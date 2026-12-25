#include "services/wifi_service.h"
#include <cassert>
#include <iostream>
unsigned long testMillis=0;
SerialStub Serial;
WiFiStub WiFi;
int main() {
    WiFiService service;
    service.begin();
    assert(WiFi.begins==1 && WiFi.scans==1 && !WiFi.autoReconnect && WiFi.txPowerCalls==1);
    assert(Serial.log.find("C3 WiFi TX max=8.5 dBm: OK")!=std::string::npos);
    assert(Serial.log.find("target_matches=2 best_rssi=-55 channel=6 auth=4")!=std::string::npos);
    assert(Serial.log.find("never_print_this")==std::string::npos);
    assert(Serial.log.find("C3 WIFI SCAN attempt=1 networks=3")!=std::string::npos);
    assert(Serial.log.find("SSID=\"other\" RSSI=-30 channel=11 auth=3")!=std::string::npos);
    assert(Serial.log.find("SSID=\"test\" RSSI=-55 channel=6 auth=4 TARGET")!=std::string::npos);
    assert(Serial.log.find("C3 WIFI SCAN END")!=std::string::npos);
    WiFi.fail(201);
    testMillis=10000;
    service.loop();
    assert(Serial.log.find("disconnect_reason=201")!=std::string::npos);
    testMillis=59999;
    service.loop();
    assert(WiFi.begins==1 && WiFi.disconnects==0);
    testMillis=60000;
    service.loop();
    assert(WiFi.disconnects==1 && WiFi.begins==1);
    testMillis=61499;
    service.loop();
    assert(WiFi.begins==1);
    testMillis=61500;
    service.loop();
    assert(WiFi.begins==2 && WiFi.scans==2 && WiFi.txPowerCalls==2);
    WiFi.connect();
    testMillis=70000;
    service.loop();
    assert(service.isConnected());
    testMillis=130000;
    service.loop();
    assert(WiFi.begins==2 && WiFi.disconnects==1);
    std::cout << "C3 WiFi diagnostics and serialized retry tests passed\n";
}
