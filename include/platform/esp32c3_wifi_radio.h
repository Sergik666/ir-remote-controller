#pragma once

#include <Arduino.h>
#include <WiFi.h>

#if !defined(CONFIG_IDF_TARGET_ESP32C3)
#error ESP32-C3 radio settings must not be used on other targets
#endif

// Some ESP32-C3 SuperMini board variants fail to transmit reliably at the
// default Wi-Fi TX power. Apply after WiFi.begin/softAP starts the radio.
// This limit was verified on the actual SuperMini in both STA and AP mode.
inline bool applyEsp32C3WifiTxPower() {
    const bool ok = WiFi.setTxPower(WIFI_POWER_8_5dBm);
    Serial.printf("C3 WiFi TX max=8.5 dBm: %s\n", ok ? "OK" : "FAIL");
    return ok;
}
