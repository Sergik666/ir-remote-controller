#pragma once
#include <cstddef>
#include <cstdint>
#include <string>
using std::size_t;
using String = std::string;
struct TestSerial {
    void println(const String&) {}
};
extern TestSerial Serial;
