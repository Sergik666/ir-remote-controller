#pragma once
#include <cstdint>
#include <cstddef>
using std::size_t;
extern uint32_t testClock;
inline unsigned long millis() { return testClock; }
struct TestSerial {
    void println(const char*) {}
    template<class... Args> void printf(const char*, Args...) {}
};
extern TestSerial Serial;
