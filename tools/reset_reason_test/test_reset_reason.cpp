#include "platform/reset_reason.h"
#include <cassert>
#include <cstring>
#if defined(ARDUINO_ARCH_ESP32)
esp_reset_reason_t testReason;
void check(esp_reset_reason_t code,const char* expected) {
    testReason=code; assert(!std::strcmp(controllerResetReason(),expected));
}
int main() {
    check(ESP_RST_POWERON,"power_on"); check(ESP_RST_SW,"software");
    check(ESP_RST_BROWNOUT,"brownout"); check(ESP_RST_PANIC,"panic");
    check(ESP_RST_WDT,"watchdog"); check(ESP_RST_INT_WDT,"watchdog");
    check(ESP_RST_TASK_WDT,"watchdog"); check(ESP_RST_EXT,"external");
    check(ESP_RST_DEEPSLEEP,"deep_sleep"); check(ESP_RST_SDIO,"unknown");
}
#elif defined(ARDUINO_ARCH_ESP8266)
rst_info resetInfo;
ESPStub ESP;
void check(unsigned code,const char* expected) {
    resetInfo.reason=code; assert(!std::strcmp(controllerResetReason(),expected));
}
int main() {
    check(REASON_DEFAULT_RST,"power_on"); check(REASON_WDT_RST,"watchdog");
    check(REASON_SOFT_WDT_RST,"watchdog"); check(REASON_EXCEPTION_RST,"panic");
    check(REASON_SOFT_RESTART,"software"); check(REASON_EXT_SYS_RST,"external");
    check(REASON_DEEP_SLEEP_AWAKE,"deep_sleep"); check(255,"unknown");
}
#endif
