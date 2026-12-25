#pragma once
#include <cstdint>
struct IRTrace {
    uint16_t pin = 0;
    unsigned beginnings = 0;
    unsigned sends = 0;
    uint32_t code = 0;
    uint16_t bits = 0;
};
extern IRTrace trace;
class IRsend {
public:
    explicit IRsend(uint16_t pin) { trace.pin = pin; }
    void begin() { ++trace.beginnings; }
    void sendNEC(uint64_t code, uint16_t bits) {
        trace.code = static_cast<uint32_t>(code);
        trace.bits = bits;
        ++trace.sends;
    }
};
