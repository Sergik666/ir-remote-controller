#pragma once
#include <Arduino.h>
#include <IRremoteESP8266.h>
#include <IRsend.h>

class IRService {
public:
    explicit IRService(uint16_t pin) : sender_(pin) {}
    void begin();
    void sendNec(uint32_t code);
    bool sendCommand(const String& name);
    String commandsJson() const;
private:
    IRsend sender_;
};
