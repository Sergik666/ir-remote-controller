#pragma once
#include <Arduino.h>
#include <vector>
class IRService {
public:
    std::vector<uint32_t> transmissions;
    void sendNec(uint32_t code) { transmissions.push_back(code); testClock += 68; }
};
