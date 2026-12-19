#pragma once
#include <cstdint>
#include <cstddef>
#include <string>
using std::size_t;
extern uint32_t testClock;
inline unsigned long millis() { return testClock; }
inline void delay(unsigned long ms) { testClock += ms; }
struct TestESP {
    std::string getResetReason() const { return "test reset"; }
    std::string getCoreVersion() const { return "3.1.2"; }
    unsigned getFreeHeap() const { return 31000; }
    unsigned getMaxFreeBlockSize() const { return 30000; }
    unsigned getHeapFragmentation() const { return 3; }
};
extern TestESP ESP;
struct TestSerial {
    void begin(unsigned long) {}
    void println(const char*) {}
    template<class... Args> void printf(const char*, Args...) {}
};
extern TestSerial Serial;
