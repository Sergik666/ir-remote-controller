#pragma once
#include <Arduino.h>
#include <vector>
class IRService {
public:
    explicit IRService(uint16_t = 0) {}
    void begin() {}
    std::vector<uint32_t> transmissions;
    void sendNec(uint32_t code) { transmissions.push_back(code); testClock += 68; }
};
