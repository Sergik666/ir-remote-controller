#pragma once
#if defined(ARDUINO_ARCH_ESP8266)
struct rst_info { unsigned reason; };
extern rst_info resetInfo;
struct ESPStub { const rst_info* getResetInfoPtr() const { return &resetInfo; } };
extern ESPStub ESP;
#endif
