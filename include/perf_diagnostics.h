#pragma once
#include <Arduino.h>

#ifndef ENABLE_PERF_DIAGNOSTICS
#define ENABLE_PERF_DIAGNOSTICS 0
#endif
#ifndef PERF_THRESHOLD_MS
#define PERF_THRESHOLD_MS 100
#endif

#if ENABLE_PERF_DIAGNOSTICS
#define IR_PERF_START(timer) const unsigned long timer = millis()
#define PERF_REPORT(timer, name, withHeap) do { \
    const unsigned long elapsed = millis() - (timer); \
    if (elapsed >= PERF_THRESHOLD_MS) { \
        if (withHeap) Serial.printf("PERF %s: %lu ms; heap=%u\n", name, elapsed, static_cast<unsigned>(ESP.getFreeHeap())); \
        else Serial.printf("PERF %s: %lu ms\n", name, elapsed); \
    } \
} while (0)
#else
#define IR_PERF_START(timer) do {} while (0)
#define PERF_REPORT(timer, name, withHeap) do {} while (0)
#endif
