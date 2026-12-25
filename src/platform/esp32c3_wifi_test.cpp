// Independent ESP32-C3 Wi-Fi test; no IR, filesystem, HTTP, MQTT or OTA.
#if defined(IR_REMOTE_C3_WIFI_TEST)
#include <Arduino.h>
#include <WiFi.h>
#include "platform/esp32c3_wifi_radio.h"
#include "wifi_config.h"

#if !defined(CONFIG_IDF_TARGET_ESP32C3)
#error This test is for ESP32-C3 only
#endif

namespace {
enum class Phase { ConnectWithoutScan, Scan, ConnectAfterScan, Finished };
Phase phase = Phase::ConnectWithoutScan;
unsigned long attemptStarted = 0, lastReport = 0;
constexpr unsigned long ATTEMPT_MS = 30000UL;

void printScan() {
    Serial.println("WIFI SCAN START");
    const int count = WiFi.scanNetworks(false, true);
    Serial.printf("WIFI SCAN networks=%d\n", count);
    int matches = 0;
    for (int i = 0; i < count && i < 256; ++i) {
        const uint8_t index = static_cast<uint8_t>(i);
        const String name = WiFi.SSID(index);
        const bool target = name == WIFI_SSID;
        if (target) ++matches;
        char safeName[33] = {};
        for (size_t j = 0; j < name.length() && j < sizeof(safeName)-1; ++j) {
            const unsigned char c = static_cast<unsigned char>(name[j]);
            safeName[j] = c < 32 || c == 127 || c == '"' ? '?' : static_cast<char>(c);
        }
        Serial.printf("[%d] SSID=\"%s\" RSSI=%ld channel=%ld auth=%d%s\n",
            i + 1, name.length() ? safeName : "<hidden>", (long)WiFi.RSSI(index),
            (long)WiFi.channel(index), (int)WiFi.encryptionType(index),
            target ? " TARGET" : "");
    }
    WiFi.scanDelete();
    Serial.printf("WIFI SCAN END target_matches=%d\n", matches);
}

void beginConnection(const char* label) {
    Serial.printf("WIFI TEST %s: connecting to %s\n", label, WIFI_SSID);
    WiFi.begin(WIFI_SSID, WIFI_PASSWORD);
    applyEsp32C3WifiTxPower();
    attemptStarted = millis();
}

void printStatus() {
    const bool connected = WiFi.status() == WL_CONNECTED;
    Serial.printf("WIFI TEST uptime=%lu phase=%u status=%d heap=%lu RSSI=%ld IP=%s\n",
        millis()/1000UL, (unsigned)phase, (int)WiFi.status(),
        (unsigned long)ESP.getFreeHeap(), connected ? (long)WiFi.RSSI() : 0L,
        WiFi.localIP().toString().c_str());
}
}  // namespace

void setup() {
    Serial.begin(115200);
    delay(3000);
    Serial.printf("\nESP32-C3 WIFI ONLY; SDK=%s\n", ESP.getSdkVersion());
    WiFi.onEvent([](WiFiEvent_t, WiFiEventInfo_t info) {
        Serial.printf("WIFI TEST disconnected reason=%u\n",
            (unsigned)info.wifi_sta_disconnected.reason);
    }, ARDUINO_EVENT_WIFI_STA_DISCONNECTED);
    WiFi.mode(WIFI_STA);
    Serial.print("WIFI TEST MAC: ");
    Serial.println(WiFi.macAddress());
    // First attempt does not scan, reconnect or change sleep settings.
    // The only radio adjustment is the verified SuperMini TX power limit.
    beginConnection("A (no explicit scan)");
}

void loop() {
    const unsigned long now = millis();
    if (now - lastReport >= 5000UL) {
        lastReport = now;
        printStatus();
    }
    switch (phase) {
    case Phase::ConnectWithoutScan:
        if (WiFi.status() == WL_CONNECTED) {
            Serial.println("WIFI TEST A: CONNECTED");
            printStatus();
            // A scan while connected may briefly affect throughput; there
            // are no other services in this test.
            printScan();
            phase = Phase::Finished;
        } else if (now - attemptStarted >= ATTEMPT_MS) {
            Serial.println("WIFI TEST A: TIMEOUT; disconnect before scan");
            WiFi.disconnect(false, false);
            attemptStarted = millis();
            phase = Phase::Scan;
        }
        break;
    case Phase::Scan:
        if (now - attemptStarted >= 2000UL) {
            printScan();
            phase = Phase::ConnectAfterScan;
            beginConnection("B (after explicit scan)");
        }
        break;
    case Phase::ConnectAfterScan:
        if (WiFi.status() == WL_CONNECTED) {
            Serial.println("WIFI TEST B: CONNECTED");
            printStatus();
            phase = Phase::Finished;
        } else if (now - attemptStarted >= ATTEMPT_MS) {
            Serial.println("WIFI TEST B: TIMEOUT; diagnostic complete");
            phase = Phase::Finished;
        }
        break;
    case Phase::Finished:
        // Don't issue additional connection requests. Periodic status
        // still shows whether the library establishes a later connection.
        break;
    }
    delay(20);
}
#endif
