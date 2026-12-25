#include "services/wifi_service.h"
#include "wifi_config.h"

#if defined(ARDUINO_ARCH_ESP32)
#include <atomic>
#if defined(CONFIG_IDF_TARGET_ESP32C3)
#include "platform/esp32c3_wifi_radio.h"
#endif
namespace {
std::atomic<unsigned> lastDisconnectReason{0};
}

void WiFiService::reportDiagnostic() const {
    Serial.printf("C3 WIFI DIAG attempt=%u status=%d scan=%d target_matches=%d best_rssi=%ld channel=%d auth=%d disconnect_reason=%u ssid=%s\n",
        attempt_, static_cast<int>(WiFi.status()), scanCount_, matches_,
        bestRssi_, bestChannel_, bestAuth_,
        lastDisconnectReason.load(std::memory_order_relaxed), WIFI_SSID);
}

void WiFiService::startAttempt() {
    ++attempt_;
    matches_ = 0;
    bestRssi_ = -127;
    bestChannel_ = 0;
    bestAuth_ = -1;
    // Scan before starting an association, not during it.
    scanCount_ = WiFi.scanNetworks(false, true);
    Serial.printf("C3 WIFI SCAN attempt=%u networks=%d\n", attempt_, scanCount_);
    for (int i = 0; i < scanCount_ && i < 256; ++i) {
        const uint8_t index = static_cast<uint8_t>(i);
        const auto ssid = WiFi.SSID(index);
        const long rssi = WiFi.RSSI(index);
        const int channel = WiFi.channel(index);
        const int auth = static_cast<int>(WiFi.encryptionType(index));
        const bool target = ssid == WIFI_SSID;
        // SSIDs are at most 32 bytes. Prevent control characters in
        // neighboring SSIDs from breaking or manipulating the serial log.
        char safeName[33] = {};
        for (size_t j = 0; j < ssid.length() && j < sizeof(safeName) - 1; ++j) {
            const unsigned char ch = static_cast<unsigned char>(ssid[j]);
            safeName[j] = (ch < 32 || ch == 127 || ch == '"') ? '?' : static_cast<char>(ch);
        }
        Serial.printf("  [%d] SSID=\"%s\" RSSI=%ld channel=%d auth=%d%s\n",
            i + 1, ssid.length() ? safeName : "<hidden>", rssi, channel, auth,
            target ? " TARGET" : "");
        if (!target) continue;
        ++matches_;
        if (matches_ == 1 || rssi > bestRssi_) {
            bestRssi_ = rssi;
            bestChannel_ = channel;
            bestAuth_ = auth;
        }
    }
    if (scanCount_ > 256) Serial.println("  Scan list truncated to 256 entries");
    Serial.println("C3 WIFI SCAN END");
    WiFi.scanDelete();
    reportDiagnostic();
    Serial.printf("C3 WiFi begin attempt=%u\n", attempt_);
    WiFi.begin(WIFI_SSID, WIFI_PASSWORD);
#if defined(CONFIG_IDF_TARGET_ESP32C3)
    applyEsp32C3WifiTxPower();
#endif
    lastReconnectAttempt = millis();
    lastDiagnostic_ = lastReconnectAttempt;
    retryWaiting_ = false;
}
#endif

void WiFiService::begin() {
    WiFi.persistent(false);
    WiFi.mode(WIFI_STA);

#if defined(ARDUINO_ARCH_ESP32)
    // ESP32 uses modem-sleep control instead of ESP8266 SleepMode.
    const bool sleepConfigured = WiFi.setSleep(false);
    Serial.printf("WiFi sleep disabled: %s\n", sleepConfigured ? "OK" : "FAIL");
    // Use one retry owner. Automatic retries can race with WiFi.reconnect().
    WiFi.setAutoReconnect(false);
    lastStatus_ = -1;
    WiFi.onEvent([](WiFiEvent_t, WiFiEventInfo_t info) {
        const unsigned reason = info.wifi_sta_disconnected.reason;
        lastDisconnectReason.store(reason, std::memory_order_relaxed);
        Serial.printf("C3 WiFi disconnected: reason=%u\n", reason);
    }, ARDUINO_EVENT_WIFI_STA_DISCONNECTED);
    Serial.print("C3 WiFi MAC: ");
    Serial.println(WiFi.macAddress());
#else
    const auto previousSleepMode = WiFi.getSleepMode();
    const bool sleepConfigured = WiFi.setSleepMode(WIFI_NONE_SLEEP);

    Serial.printf(
        "WiFi sleep: previous=%d current=%d result=%s\n",
        static_cast<int>(previousSleepMode),
        static_cast<int>(WiFi.getSleepMode()),
        sleepConfigured ? "OK" : "FAIL"
    );

    WiFi.setAutoReconnect(true);

    connectedHandler = WiFi.onStationModeGotIP(
        [](const WiFiEventStationModeGotIP& event) {
            Serial.println("WiFi connected!");
            Serial.print("IP address: ");
            Serial.println(event.ip);
        }
    );

    disconnectedHandler = WiFi.onStationModeDisconnected(
        [](const WiFiEventStationModeDisconnected& event) {
            Serial.printf(
                "WiFi disconnected. Reason: %u\n",
                static_cast<unsigned>(event.reason)
            );
        }
    );

#endif

#if defined(ARDUINO_ARCH_ESP32)
    startAttempt();
#else
    Serial.printf("Connecting to WiFi: %s\n", WIFI_SSID);

    WiFi.begin(WIFI_SSID, WIFI_PASSWORD);

    lastReconnectAttempt = millis();
#endif
}

void WiFiService::loop() {
    const unsigned long now = millis();
#if defined(ARDUINO_ARCH_ESP32)
    // Poll on the main loop; avoids cross-task logging and event API differences.
    const int current = static_cast<int>(WiFi.status());
    if (current != lastStatus_) {
        lastStatus_ = current;
        if (current == WL_CONNECTED) {
            Serial.println("WiFi connected!");
            Serial.print("IP address: ");
            Serial.println(WiFi.localIP());
        } else {
            Serial.printf("WiFi status: %d\n", current);
        }
    }
    if (now - lastDiagnostic_ >= 10000UL) {
        lastDiagnostic_ = now;
        reportDiagnostic();
    }
    if (isConnected()) {
        retryWaiting_ = false;
        lastReconnectAttempt = now;
        return;
    }
    if (retryWaiting_) {
        if (now - lastReconnectAttempt >= RETRY_SETTLE_MS) startAttempt();
        return;
    }
    if (now - lastReconnectAttempt >= ATTEMPT_MS) {
        Serial.println("C3 WiFi attempt timed out; disconnecting before retry");
        reportDiagnostic();
        // Do not turn the radio off or erase stored credentials.
        WiFi.disconnect(false, false);
        lastReconnectAttempt = millis();
        retryWaiting_ = true;
    }
#else

    if (isConnected()) {
        lastReconnectAttempt = now;
        return;
    }

    if (now - lastReconnectAttempt >= RECONNECT_INTERVAL) {
        lastReconnectAttempt = now;

        Serial.printf(
            "WiFi recovery: forcing reconnect, status=%d\n",
            static_cast<int>(WiFi.status())
        );

        WiFi.reconnect();
    }
#endif
}

bool WiFiService::isConnected() const {
    return WiFi.status() == WL_CONNECTED;
}
