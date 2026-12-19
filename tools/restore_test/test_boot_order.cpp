#include <Arduino.h>
#include <LittleFS.h>
#include "services/wifi_service.h"
#include "services/restore_service.h"
#include <cassert>
#include <iostream>

uint32_t testClock = 0;
TestSerial Serial;
TestESP ESP;
TestFS LittleFS;
BootWiFi WiFi;
unsigned wifiStarts = 0, webStarts = 0, mqttStarts = 0;
uint32_t networkStartTime = 0;
bool configReady = true;
extern IRService irService;
extern RestoreService restoreService;
void setup();
void loop();

void checkBoot(unsigned expectedIR, unsigned minWait) {
    testClock = 0;
    irService.transmissions.clear();
    wifiStarts = webStarts = mqttStarts = 0;
    WiFi = BootWiFi{}; // Arduino core 3.x starts with WiFi off.
    setup();
    assert(irService.transmissions.size() == expectedIR);
    assert(!restoreService.busy());
    assert(wifiStarts == 1 && webStarts == 1 && mqttStarts == 1);
    assert(networkStartTime >= minWait);
    if (!expectedIR) assert(networkStartTime == 0);
    loop(); loop();
    assert(irService.transmissions.size() == expectedIR);
    assert(wifiStarts == 1 && webStarts == 1 && mqttStarts == 1);
}

int main() {
    checkBoot(0, 0);
    RestorePlan plan;
    plan.enabled = true; plan.count = 2;
    plan.steps[0].code = 0xFFA25D;
    plan.steps[1].code = 0xFF7A85; plan.steps[1].delay_ms = 500;
    assert(restoreService.save(plan));
    checkBoot(2, 5000 + 500 + 2 * 68);
    assert(irService.transmissions[0] == 0xFFA25D);
    assert(irService.transmissions[1] == 0xFF7A85);
    plan.count = 1; plan.steps[0].code = 0xFFE21D;
    assert(restoreService.save(plan));
    checkBoot(1, 5000 + 68);
    assert(irService.transmissions[0] == 0xFFE21D);
    plan.enabled = false; assert(restoreService.save(plan));
    checkBoot(0, 0);
    LittleFS.files["/restore.bin"][0] ^= 1;
    checkBoot(0, 0);
    configReady = false;
    checkBoot(0, 0);
    std::cout << "Boot order tests passed: ON sequence, OFF, disabled, missing, corrupt, unavailable storage.\n";
}
